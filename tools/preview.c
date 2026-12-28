/* Shows the screens on a PC without the emulator. usage: preview OUT_DIR < script      REAL=1: with YouTube's own answers
 * script lines: tap X Y | press X Y | move X Y | release | drag X1 Y1 X2 Y2 | wait MS | really MS | still MS (counts what is drawn) | state N | account N | shot NAME
 * What the screens keep is in OUT_DIR/library.txt. */
#include <lvgl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../src/ui.h"
#include "../src/account.h"
#include "../src/net.h"
#include "../src/youtube.h"
extern int english;                     /* src/ui.c: the made-up answers follow it, as those of YouTube do */
static uint32_t now, frame[1280 * 640];
static int px, py, down, closed;
static uint32_t tick(void) { return now; }
static void clock_now(char *s) { strcpy(s, "14:05"); }
static void quit(void) { closed = 1; puts("closed"); }
/* stand-ins for a video file; a dark blue area takes the place of its picture */
static int file_paused, file_ms;
static int forced = -1;
static void file_open(const char *p, int ms) { printf("open %s at %d\n", p, ms); file_paused = 0; file_ms = ms; }
static void file_close(void) { puts("close"); }
static void file_pause(int p) { printf("pause %d\n", p); file_paused = p; }
static void file_seek(int ms) { printf("seek %d\n", ms); file_ms = ms; }
static enum ui_play file_state(int *ms) { *ms = file_ms; return forced >= 0 ? forced : file_paused ? PLAY_PAUSED : PLAY_RUNNING; }
static int drawn;
static void flush(lv_display_t *d, const lv_area_t *a, uint8_t *p)
{ drawn++;
    int w = a->x2 - a->x1 + 1;
    for (int y = a->y1; y <= a->y2; y++, p += w * 4) memcpy(frame + y * 1280 + a->x1, p, w * 4);
    lv_display_flush_ready(d);
}
static int searched, page;
static struct ui_account who;
static void sign(enum ui_sign s) { printf("sign %d\n", s); if (s == SIGN_IN) who.state = ACCOUNT_ASKING; else memset(&who, 0, sizeof who); }
static void account(struct ui_account *a) { *a = who; }
static void look_up(const char *w, enum ui_list from) { printf("search %s, %d\n", w, from); page = 0; searched = strstr(w, "нема") ? 2 : 1; }
static void more(const char *next, enum ui_list from) { printf("more \"%s\", %d\n", next, from); page = atoi(next); }
static int next_page(char *to, int size) { if (page >= 8 || searched == 2) return 0; return snprintf(to, size, "%d", page + 1); }
static int found(struct ui_result *r, int most)
{
    if (searched == 2) return UI_NO_ANSWER;
    static const char *const t[] = {"Ранкова дорога через Карпати: повний маршрут на вихідні без платних доріг", "Вечірній Львів з висоти 🎯 #львів", "Борщ: класичний рецепт", "Озеро Синевир"};
    for (int i = 0; i < 12 && i < most; i++) {
        sprintf(r[i].path, "yt:%011d", i + searched + page * 11); strcpy(r[i].title, t[i % 4]); strcpy(r[i].channel, i & 1 ? "Канал про все" : "Їжа та подорожі"); strcpy(r[i].about, (english ? "81K views · 2 days ago" : "81 тис. переглядів · 2 дні тому"));
        r[i].face[0] = 0; r[i].seconds = 5450 + i;
    }
    return 12;
}
static void channel(struct ui_channel *c) { strcpy(c->id, "UCabcdefghijklmnopqrstuv"); strcpy(c->name, "Канал про все на світі"); strcpy(c->about, english ? "159K subscribers · 1.6K videos" : "159 тис. підписників · 1,6 тис. відео"); c->face[0] = 0; }
static const uint32_t *picture(const char *p)
{
    static uint32_t c[UI_PICTURE_W * UI_PICTURE_H];
    for (int i = 0; i < UI_PICTURE_W * UI_PICTURE_H; i++) c[i] = 0xff000000 | (i % UI_PICTURE_W) << 15 | (i / UI_PICTURE_W);
    return p[0] == 'y' && p[13] != '2' ? c : 0;
}
static int scene(const char *p, int ms, uint32_t *to) { (void)p; for (int i = 0; i < UI_SCENE_W * UI_SCENE_H; i++) to[i] = 0xff000000 | (i % UI_SCENE_W) << 16 | ms / 1000 % 256; return 1; }
static int quality(int h) { static int q = 720; if (h) q = h; return q; }
static const char *reason(void) { return ""; }
static char spoken[16] = "uk";
static void sound(const char *l) { printf("sound \"%s\"\n", l); strcpy(spoken, *l ? l : "uk"); }
static int sounds(struct ui_sound *s, int most) { (void)most; s[0] = (struct ui_sound){"en-US", "Англійська (US)", 0, !strcmp(spoken, "en-US")}; s[1] = (struct ui_sound){"uk", "Українська (оригінал)", 1, !strcmp(spoken, "uk")}; return 2; }
static int file_length(void) { return 1500000; }
static int file_loaded(void) { return file_ms + 200000; }
static char store[400];
static int load(char *to, int size) { FILE *f = fopen(store, "r"); int n = f ? (int)fread(to, 1, size, f) : -1; if (f) fclose(f); return n; }
static void save(const char *text) { FILE *f = fopen(store, "w"); fputs(text, f); fclose(f); printf("saved %d bytes\n", (int)strlen(text)); }
static void read_touch(lv_indev_t *i, lv_indev_data_t *d) { (void)i; d->point.x = px; d->point.y = py; d->state = down; }
static void run(int ms) { for (; ms > 0; ms -= 5) { now += 5; if (!file_paused) file_ms += 5; lv_timer_handler(); } }
int main(int c, char **v)
{
    static uint32_t buf[1280 * 160];
    const struct ui_host host = {getenv("UNIT") ? getenv("UNIT") : "", yt_speak, clock_now, quit, file_open, file_close, file_pause, file_seek, file_state, file_length, file_loaded, look_up, more, next_page, found, channel, picture, scene, quality, sound, sounds, reason, sign, account, load, save};
    static struct ui_host real; real = host;
    if (getenv("REAL")) { account_init(v[1]); real.sign = account_do; real.account = account_look; yt_start(); real.search = yt_search; real.found = yt_found; real.channel = yt_channel; real.more = yt_more; real.next = yt_next; real.picture = yt_picture; real.scene = yt_scene; }
    char line[200], name[80]; int a, b, x, y;
    (void)c;
    snprintf(store, sizeof store, "%s/library.txt", v[1]);
    lv_init(); lv_tick_set_cb(tick);
    lv_display_t *d = lv_display_create(1280, 640);
    lv_display_set_buffers(d, buf, NULL, sizeof buf, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(d, flush);
    lv_indev_t *i = lv_indev_create(); lv_indev_set_type(i, LV_INDEV_TYPE_POINTER); lv_indev_set_read_cb(i, read_touch);
    ui_add_video("/test/one.mp4", "Тестове відео", "SD-картка 1", "", "", 60); ui_create(&real); run(100);
    while (fgets(line, sizeof line, stdin)) {
        if (sscanf(line, "tap %d %d", &px, &py) == 2) { down = 1; run(80); down = 0; run(200); }
        else if (sscanf(line, "drag %d %d %d %d", &a, &b, &x, &y) == 4) {
            px = a; py = b; down = 1; run(30);
            for (int s = 1; s <= 20; s++) { px = a + (x - a) * s / 20; py = b + (y - b) * s / 20; run(16); }
            down = 0; run(700);
        }
        else if (sscanf(line, "press %d %d", &px, &py) == 2) { down = 1; run(60); }
        else if (sscanf(line, "move %d %d", &x, &y) == 2) { a = px; b = py; for (int s = 1; s <= 15; s++) { px = a + (x - a) * s / 15; py = b + (y - b) * s / 15; run(16); } }
        else if (!strncmp(line, "release", 7)) { down = 0; run(120); }
        else if (sscanf(line, "really %d", &a) == 1) for (; a > 0; a -= 20) { usleep(20000); run(20); }
        else if (sscanf(line, "state %d", &forced) == 1) run(400);
        else if (sscanf(line, "streams %79s", name) == 1) { static char w[8192]; static volatile int no; printf("streams: %d\n", yt_streams(name, w, sizeof w, &no)); }
        else if (sscanf(line, "wait %d", &a) == 1) run(a);
        else if (sscanf(line, "account %d", &a) == 1) {         /* 0: nobody, 1: asking, 2: a code, 3: signed in, 4: it did not work */
            memset(&who, 0, sizeof who); who.state = a == 4 ? 0 : a;
            if (a == 2) { strcpy(who.code, "ABC-DEF-GHJK"); strcpy(who.address, "https://www.google.com/device"); who.seconds = 1795; }
            if (a == 3) strcpy(who.name, "Тест Тестовий");
            if (a == 4) who.note = NOTE_CODE_OVER;
            run(300);
        }
        else if (sscanf(line, "still %d", &a) == 1) { drawn = 0; run(a); printf("drawn %d times in %d ms\n", drawn, a); }
        else if (sscanf(line, "shot %79s", name) == 1) {
            char path[400]; snprintf(path, sizeof path, "%s/%s.ppm", v[1], name);
            FILE *f = fopen(path, "wb"); fprintf(f, "P6 1280 640 255\n");
            struct ui_rect r = {0}; int over, fill;
            enum ui_film film = ui_film(&r, &over, &fill);
            static uint32_t out[1280 * 640];
            memcpy(out, frame, sizeof out);
            for (int y = r.y; film && y < r.y + r.h; y++) for (int x = r.x; x < r.x + r.w; x++) {
                int k = y * 1280 + x, bar = !fill && (x - r.x < r.w / 18 || x - r.x >= r.w - r.w / 18);
                uint32_t under = bar ? 0 : (uint32_t)(60 + 120 * (x - r.x) / r.w) << 16 | (90 + 90 * (y - r.y) / r.h) << 8 | 150, top = frame[k], a = top >> 24, sum = 0;
                if (film == FILM_FULL && over) for (int c = 0; c < 24; c += 8) sum |= (((top >> c & 255) * a + (under >> c & 255) * (255 - a)) / 255) << c;
                out[k] = film == FILM_FULL && over ? sum : under;
            }
            for (int k = 0; k < 1280 * 640; k++) { fputc(out[k] >> 16, f); fputc(out[k] >> 8, f); fputc(out[k], f); }
            fclose(f);
        }
    }
    return 0;
}
