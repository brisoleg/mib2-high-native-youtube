/*
 * MIBTube: native program on the Discover Pro main display. This file is the QNX side: window, picture, touch, time.
 * The screens are in ui.c; LVGL draws them with the CPU into memory.
 *
 * Needs no QNX SDK: the firmware's own libraries are resolved at run time.
 * The screens are one texture, the video is another one, under it or in a corner. They are shown with
 * glDrawTextureNV, which the P4521 driver has and which needs no shader. Without that function (the emulator's GL bridge) a small shader does the same.
 *
 * usage: mibtube [displayable] [seconds]     0 seconds: until closed on screen
 * The displayable must be a number the firmware's displaymanager knows: 43
 * (DISPLAYABLE_DIGITAL_VIDEOPLAYER_1) and 3 show up, 200 stays black.
 */
#include <lvgl.h>
#include "qnx.h"
#include "library.h"
#include "net.h"
#include "media.h"
#include "play.h"
#include "touch.h"
#include "start.h"
#include "store.h"
#include "ui.h"
#include "verify.h"
#include "account.h"
#include "youtube.h"

enum { W = 1280, H = 640, LINES = 160 };
enum { GL_TEXTURE_2D = 0x0DE1, GL_RGBA = 0x1908, GL_BGRA = 0x80E1, GL_UNSIGNED_BYTE = 0x1401, GL_FLOAT = 0x1406 };
static char **env;
static void *dpy, *surf;
static struct {
    int (*swap)(void *, void *);
    u32 (*error)(void);
    void (*gen)(int, u32 *), (*sub)(u32, int, int, int, int, int, u32, u32, const void *);
    void (*draw_texture)(u32, u32, float, float, float, float, float, float, float, float, float);
    void (*draw_arrays)(u32, int, int);
    void (*mask)(u32, u32, u32, u32);
    void (*clear)(u32), (*enable)(u32), (*disable)(u32), (*bind)(u32, u32);
    void (*param)(u32, u32, int), (*view)(int, int, int, int), (*scissor)(int, int, int, int);
    void (*image)(u32, int, int, int, int, int, u32, u32, const void *);
} gl;
static u32 screens, film, format, frames, busy_ms;
static int blends, quit, screens_changed, film_w, film_h, looking;

static u32 now_ms(void)
{
    struct qnx_time t;
    clock_gettime(2, &t);                               /* CLOCK_MONOTONIC */
    return t.sec * 1000 + t.nsec / 1000000;
}

static void *need(void *lib, const char *name)
{
    void *p = dlsym(lib, name);
    if (!p) { LOG("missing symbol %s\n", name); _exit(2); }
    return p;
}

/* The firmware's own display tool, as a separate process. It needs most of a second, so it is started early where
 * possible; nobody ever waits longer than 3 seconds for it. */
struct tool { int pid; u32 start; const char *name; };

static struct tool dmdt(const char *a, const char *b, const char *c)
{
    static const char path[] = "/eso/bin/apps/dmdt";
    struct tool t = {spawnle(3, path, path, a, b, c, (char *)0, env), now_ms(), a};     /* P_NOWAITO */
    if (t.pid < 0) LOG("dmdt %s: cannot start\n", a);
    return t;
}

static void finish(struct tool t)
{
    if (t.pid < 0) return;
    while (!kill(t.pid, 0) && now_ms() - t.start < 3000) usleep(5000);
    if (!kill(t.pid, 0)) { LOG("dmdt %s: STUCK, killed\n", t.name); kill(t.pid, 9); }
    else LOG("dmdt %s: %u ms\n", t.name, now_ms() - t.start);
}

/* ---- picture ---- */
static int shader_path(void *lib)
{
    static const char *vs = "attribute vec2 p; varying vec2 t;"
                            "void main() { t = vec2(p.x + 1.0, 1.0 - p.y) * 0.5; gl_Position = vec4(p, 0.0, 1.0); }";
    static const char *fs = "precision mediump float; varying vec2 t; uniform sampler2D s;"
                            "void main() { gl_FragColor = texture2D(s, t).bgra; }";
    static const float corner[] = {-1, -1, 1, -1, -1, 1, 1, 1};
    u32 (*create)(u32) = need(lib, "glCreateShader"), (*program)(void) = need(lib, "glCreateProgram");
    void (*source)(u32, int, const char **, const int *) = need(lib, "glShaderSource");
    void (*compile)(u32) = need(lib, "glCompileShader"), (*attach)(u32, u32) = need(lib, "glAttachShader");
    void (*bind)(u32, u32, const char *) = need(lib, "glBindAttribLocation"), (*link)(u32) = need(lib, "glLinkProgram");
    void (*status)(u32, u32, int *) = need(lib, "glGetProgramiv"), (*use)(u32) = need(lib, "glUseProgram");
    void (*pointer)(u32, int, u32, u32, int, const void *) = need(lib, "glVertexAttribPointer");
    void (*enable)(u32) = need(lib, "glEnableVertexAttribArray");
    u32 v = create(0x8B31), f = create(0x8B30), p = program();
    int ok = 0;
    source(v, 1, &vs, 0); compile(v); source(f, 1, &fs, 0); compile(f);
    attach(p, v); attach(p, f); bind(p, 0, "p"); link(p); status(p, 0x8B82, &ok);
    if (!ok) return 0;
    use(p); pointer(0, 2, GL_FLOAT, 0, 0, corner); enable(0);
    gl.draw_arrays = need(lib, "glDrawArrays");
    return 1;
}

static void try_blending(void *lib);

static u32 texture(int filter)
{
    u32 t;
    gl.gen(1, &t); gl.bind(GL_TEXTURE_2D, t);
    gl.param(GL_TEXTURE_2D, 0x2801, filter); gl.param(GL_TEXTURE_2D, 0x2800, filter);       /* min, mag */
    gl.param(GL_TEXTURE_2D, 0x2802, 0x812F); gl.param(GL_TEXTURE_2D, 0x2803, 0x812F);       /* clamp to edge */
    return t;
}

static void picture_open(void *egl, void *lib)
{
    void *(*address)(const char *) = need(egl, "eglGetProcAddress");
    void (*color)(float, float, float, float) = need(lib, "glClearColor");
    gl.swap = need(egl, "eglSwapBuffers"); gl.sub = need(lib, "glTexSubImage2D"); gl.gen = need(lib, "glGenTextures");
    gl.mask = need(lib, "glColorMask"); gl.clear = need(lib, "glClear"); gl.bind = need(lib, "glBindTexture");
    gl.enable = need(lib, "glEnable"); gl.disable = need(lib, "glDisable"); gl.param = need(lib, "glTexParameteri");
    gl.view = need(lib, "glViewport"); gl.scissor = need(lib, "glScissor"); gl.image = need(lib, "glTexImage2D");
    /* The driver may give an address for a name it does not know: its list decides. */
    const char *(*text)(u32) = need(lib, "glGetString");
    const char *can = text(0x1F03);
    gl.error = need(lib, "glGetError");
    LOG("driver: %s, %s, %s\n", text(0x1F00), text(0x1F01), text(0x1F02));
    int draws = can && strstr(can, "GL_NV_draw_texture"), bgra = can && strstr(can, "GL_EXT_texture_format_BGRA8888");
    LOG("driver: NV_draw_texture %s, BGRA %s\n", draws ? "yes" : "no", bgra ? "yes" : "no");
    gl.draw_texture = draws && bgra ? address("glDrawTextureNV") : 0;
    if (!gl.draw_texture && !shader_path(lib)) { LOG("no way to show a picture\n"); _exit(4); }
    format = gl.draw_texture ? GL_BGRA : GL_RGBA;       /* LVGL's order is B, G, R, X; the shader swaps by itself */
    color(0, 0, 0, 1);
    film = texture(0x2601);                             /* linear: the video is stretched */
    screens = texture(0x2600);                          /* nearest */
    gl.image(GL_TEXTURE_2D, 0, format, W, H, 0, format, GL_UNSIGNED_BYTE, 0);
    LOG("picture: %s\n", gl.draw_texture ? "glDrawTextureNV" : "shader");
    try_blending(lib);
}

static void draw(u32 t, int x, int y, int w, int h)     /* y from the bottom, as GL counts */
{
    if (gl.draw_texture) { gl.draw_texture(t, 0, x, y, x + w, y + h, 0, 0, 1, 1, 0); return; }
    gl.bind(GL_TEXTURE_2D, t); gl.view(x, y, w, h); gl.draw_arrays(5, 0, 4);
}

/* The video in a rectangle (y from the top): all of it with black beside it, or filling it, cut at the edges. */
static void draw_film(struct ui_rect r, int fill)
{
    int w = r.w, h = r.w * film_h / film_w;
    if ((h > r.h) != fill) { h = r.h; w = r.h * film_w / film_h; }
    int x = r.x + (r.w - w) / 2, y = H - r.y - r.h + (r.h - h) / 2;
    if (gl.draw_texture && fill) {                      /* only what is on the screen */
        float cut_x = (float)(w - r.w) / 2 / w, cut_y = (float)(h - r.h) / 2 / h;
        gl.draw_texture(film, 0, r.x, H - r.y - r.h, r.x + r.w, H - r.y, 0, cut_x, 1 - cut_y, 1 - cut_x, cut_y);
    } else draw(film, x, y, w, h);
}

/* The screens; under them the video, seen through what is transparent, or on them the small one. */
static void show(void)
{
    struct ui_rect r;
    int over, fill;
    enum ui_film on = ui_film(&r, &over, &fill);
    gl.mask(1, 1, 1, 1); gl.clear(0x4000); gl.mask(1, 1, 1, 0);         /* keep alpha 1: the window must stay opaque */
    if (on != FILM_FULL) draw(screens, 0, 0, W, H);
    if (on != FILM_NONE && film_w) draw_film(r, fill);
    if (on == FILM_FULL && over && blends) {
        gl.enable(0x0BE2); draw(screens, 0, 0, W, H); gl.disable(0x0BE2);
    } else if (on == FILM_FULL && over) {               /* no transparency: the controls stand on black */
        static const int part[][2] = {{0, 100}, {225, 215}, {490, 150}}, all[][2] = {{0, H}, {0, 0}, {0, 0}};
        const int (*band)[2] = over > 1 ? all : part;
        gl.enable(0x0C11);                              /* scissor */
        for (int i = 0; i < 3; i++) { gl.scissor(0, H - band[i][0] - band[i][1], W, band[i][1]); draw(screens, 0, 0, W, H); }
        gl.disable(0x0C11);
    }
    if (!gl.swap(dpy, surf)) { LOG("swap failed\n"); quit = 1; }
    screens_changed = 0;
    frames++;
}

/* Does the driver really mix what is transparent? It is asked to, and looked at, before anything is on the screen. */
static void try_blending(void *lib)
{
    void (*blend)(u32, u32) = dlsym(lib, "glBlendFunc");
    void (*read_back)(int, int, int, int, u32, u32, void *) = dlsym(lib, "glReadPixels");
    static u32 half[16];
    unsigned char seen[4] = {0};
    if (!blend || !read_back) { LOG("blending: no functions\n"); return; }
    for (int i = 0; i < 16; i++) half[i] = 0x80ffffff;
    u32 t = texture(0x2600);
    gl.image(GL_TEXTURE_2D, 0, format, 4, 4, 0, format, GL_UNSIGNED_BYTE, half);
    blend(0x0302, 0x0303);                              /* SRC_ALPHA, ONE_MINUS_SRC_ALPHA */
    gl.mask(1, 1, 1, 1); gl.clear(0x4000);
    gl.enable(0x0BE2); draw(t, 0, 0, 64, 64); gl.disable(0x0BE2);
    read_back(32, 32, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, seen);
    blends = seen[0] > 100 && seen[0] < 156 && seen[1] > 100 && seen[1] < 156;
    LOG("blending: %s, white at one half gives %d %d %d\n", blends ? "yes" : "NO", seen[0], seen[1], seen[2]);
}

static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *pixels)
{
    gl.bind(GL_TEXTURE_2D, screens);
    gl.sub(GL_TEXTURE_2D, 0, a->x1, a->y1, a->x2 - a->x1 + 1, a->y2 - a->y1 + 1, format, GL_UNSIGNED_BYTE, pixels);
    if (lv_display_flush_is_last(d)) screens_changed = 1;
    lv_display_flush_ready(d);
}

/* Shows whatever is new. A video picture and a change of the screens go out together. */
static void show_new(void)
{
    static int before;
    struct ui_rect r;
    int w, h, over, fill;
    enum ui_film on = ui_film(&r, &over, &fill);
    int now = on << 3 | over << 1 | fill;
    static int lead;                                    /* 1/16 ms: how long the last pictures took to show */
    u32 begun = now_ms();
    const uint8_t *pixels = on ? media_picture(lead / 16, &w, &h) : 0;
    if (!on || media_state() == MEDIA_OPENING) { if (film_w) screens_changed = 1; film_w = 0; }         /* not the last picture of the video before */
    if (pixels) {
        static int size_w, size_h;
        gl.bind(GL_TEXTURE_2D, film);
        if (w != size_w || h != size_h) gl.image(GL_TEXTURE_2D, 0, format, w, h, 0, format, GL_UNSIGNED_BYTE, pixels);
        else gl.sub(GL_TEXTURE_2D, 0, 0, 0, w, h, format, GL_UNSIGNED_BYTE, pixels);
        film_w = size_w = w; film_h = size_h = h;
    }
    if (pixels || screens_changed || now != before) show();
    if (pixels) {
        int took = (int)(now_ms() - begun);
        lead += (took < 60 ? took : 60) - lead / 16;
    }
    before = now;
}

/* ---- touch and time ---- */
static void read_touch(lv_indev_t *dev, lv_indev_data_t *data)
{
    static int lost, x, y, down;
    struct touch t;
    int r = 0;
    (void)dev;
    if (looking) {                                      /* one tap on the first card, 8 seconds after the first call */
        static u32 first;
        if (!first) first = now_ms();
        u32 at = now_ms() - first;
        data->point.x = 330; data->point.y = 170;
        data->state = at > 8000 && at < 8200 ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
        return;
    }
    while (!lost && (r = touch_poll(&t)) > 0) {
        if (t.action != TOUCH_PRESS && t.action != TOUCH_DRAG && t.action != TOUCH_RELEASE) continue;
        x = t.x; y = t.y; down = t.action != TOUCH_RELEASE;
        data->continue_reading = true;                  /* one event a call, so that a quick tap is not lost */
        break;
    }
    if (r < 0) { LOG("touch connection lost\n"); lost = 1; down = 0; }
    data->point.x = x; data->point.y = y;
    data->state = down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void clock_now(char out[8])
{
    u32 t = time(0);
    if (t < 1600000000u || !strftime(out, 8, "%H:%M", localtime(&t))) out[0] = 0;   /* the unit has no time yet */
}

static void ask_quit(void) { quit = 1; }

static const char *variable(const char *name)
{
    size_t n = strlen(name);
    for (char **e = env; *e; e++) if (!strncmp(*e, name, n) && (*e)[n] == '=') return *e + n + 1;
    return 0;
}

__attribute__((used)) void start_c(u32 *sp)
{
    start_libc(sp);
    int argc = (int)sp[0]; char **argv = (char **)(sp + 1);
    int displayable = argc > 1 ? atoi(argv[1]) : 43, seconds = argc > 2 ? atoi(argv[2]) : 0;
    env = argv + argc + 1;
    if (argc > 2 && !strcmp(argv[1], "verify")) _exit(verify(argv[2]));
    u32 start = now_ms();
    const char *focus = variable("MIBTUBE_FOCUS");      /* before anything else is opened: is that pipe really there? */
    int requests = focus ? atoi(focus) : -1;
    if (focus && fcntl(requests, 1) < 0) { LOG("the pipe to the HMI is missing: no sound\n"); _exit(6); }
    play_init(focus ? 0 : -1, requests);
    const char *trusted = variable("MIBTUBE_CA");
    net_certificates(trusted ? trusted : "/no/list");   /* without a list no https */
    media_resolve = yt_streams;
    store_init(variable("MIBTUBE_DATA"));
    account_init(variable("MIBTUBE_DATA"));
    yt_start();
    char number[12];
    snprintf(number, sizeof number, "%d", displayable);
    struct tool context = dmdt("dc", "100", number);    /* context 100 = our layer only */
    void *egl = dlopen("libEGL.so", 1), *lib = dlopen("libGLESv2.so", 1), *di = dlopen("libdisplayinit.so", 1);
    if (!egl || !lib || !di) { LOG("dlopen egl=%p gl=%p displayinit=%p: %s\n", egl, lib, di, dlerror()); _exit(1); }
    ((void (*)(int, int))need(di, "display_init"))(0, 0);
    dpy = ((void *(*)(void *))need(egl, "eglGetDisplay"))(0);
    int major = 0, minor = 0, n = 0, kd = 0;
    int ok = ((int (*)(void *, int *, int *))need(egl, "eglInitialize"))(dpy, &major, &minor);
    LOG("EGL %d.%d init=%d\n", major, minor, ok);
    static const int want[] = {0x3033, 4, 0x3024, 8, 0x3023, 8, 0x3022, 8, 0x3021, 8, 0x3040, 4, 0x3038};
    static const int es2[] = {0x3098, 2, 0x3038};
    void *cfg[4] = {0}, *win = 0;
    ((int (*)(void *, const int *, void **, int, int *))need(egl, "eglChooseConfig"))(dpy, want, cfg, 4, &n);
    if (n < 1) { LOG("no EGL config\n"); _exit(3); }
    ((void (*)(void *, void *, int, int, int, void **, int *))need(di, "display_create_window"))
        (dpy, cfg[0], W, H, displayable, &win, &kd);
    surf = ((void *(*)(void *, void *, void *, const int *))need(egl, "eglCreateWindowSurface"))(dpy, cfg[0], win, 0);
    void *ctx = ((void *(*)(void *, void *, void *, const int *))need(egl, "eglCreateContext"))(dpy, cfg[0], 0, es2);
    ok = ((int (*)(void *, void *, void *, void *))need(egl, "eglMakeCurrent"))(dpy, surf, surf, ctx);
    LOG("window %d: win=%p surface=%p context=%p current=%d\n", displayable, win, surf, ctx, ok);
    if (!surf || !ctx || !ok) _exit(4);
    picture_open(egl, lib);
    LOG("window ready after %u ms\n", now_ms() - start);

    static u32 lines[W * LINES];
    const char *unit = variable("MIBTUBE_LANGUAGE");        /* from the HMI: hmi/src/Native.java */
    const struct ui_host host = {unit ? unit : "", yt_speak, clock_now, ask_quit, play_open, play_close, play_pause, play_seek, play_state, media_length, media_loaded,
                                        yt_search, yt_more, yt_next, yt_found, yt_channel, yt_picture, yt_scene, yt_quality, yt_sound, yt_sounds, yt_reason, account_do, account_look, store_load, store_save};
    lv_init();
    lv_tick_set_cb(now_ms);
    lv_display_t *screen = lv_display_create(W, H);
    lv_display_set_buffers(screen, lines, 0, sizeof lines, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(screen, flush);
    looking = variable("MIBTUBE_LOOK") != 0;            /* unit/try.sh: opens the first video by itself, no touches */
    if (looking || !touch_open()) {
        lv_indev_t *dev = lv_indev_create();
        lv_indev_set_type(dev, LV_INDEV_TYPE_POINTER);
        lv_indev_set_read_cb(dev, read_touch);
    }
    library_scan();
    LOG("videos found after %u ms\n", now_ms() - start);
    ui_create(&host);
    lv_refr_now(screen);
    show_new();
    LOG("first frame after %u ms, driver error %x\n", now_ms() - start, gl.error());
    finish(context);
    finish(dmdt("sc", "0", "100"));                     /* main display -> context 100 */
    LOG("on screen after %u ms\n", now_ms() - start);

    u32 begun = now_ms(), report = begun, shown = frames;
    while (!quit && (!seconds || now_ms() - begun < (u32)seconds * 1000)) {
        if (!access("/tmp/mibtube.stop", 0)) { LOG("asked to stop\n"); break; }
        u32 t = now_ms(), wait = lv_timer_handler();
        play_poll();
        show_new();
        busy_ms += now_ms() - t;
        if (now_ms() - report >= 2000) {
            if (frames - shown > 10) LOG("%u frames in %u ms, busy %u ms\n", frames - shown, now_ms() - report, busy_ms);
            if (media_state() == MEDIA_READY && frames - shown > 10) media_report();
            report = now_ms(); shown = frames; busy_ms = 0;
        }
        int ms;
        if (wait > 4 && media_state() == MEDIA_READY && play_state(&ms) == PLAY_RUNNING) wait = 4;         /* pictures come at their own time */
        usleep((wait < 10 ? wait ? wait : 1 : 10) * 1000);
    }
    /* Give the display back first, then close the window and KD: a KD thread is still running, and a plain exit()
     * unloads the libraries under it. */
    LOG("closing, driver error %x\n", gl.error());
    ui_leave();
    play_close();
    finish(dmdt("sb", "0", 0));
    store_finish();
    ((int (*)(void *, void *, void *, void *))need(egl, "eglMakeCurrent"))(dpy, 0, 0, 0);
    ((int (*)(void *, void *))need(egl, "eglDestroySurface"))(dpy, surf);
    ((int (*)(void *, void *))need(egl, "eglDestroyContext"))(dpy, ctx);
    ((int (*)(void *))need(egl, "eglTerminate"))(dpy);
    ((void (*)(int))need(di, "display_destroy_window"))(kd);
    ((void (*)(void))need(di, "display_deinit"))();
    LOG("done\n");
    _exit(0);
}

__attribute__((naked, used)) void _start(void) { __asm__("mov r0, sp\n bic sp, sp, #7\n bl start_c\n"); }
