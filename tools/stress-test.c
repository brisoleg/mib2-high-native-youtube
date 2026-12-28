/*
 * Opens and closes YouTube videos again and again while pictures load, to find broken memory. Runs on a PC and on the
 * unit; no screen and no sound needed.   usage: stress-test SECONDS [FILE: this one instead of YouTube]
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <libavutil/mem.h>
#include <libswscale/swscale.h>
#include "media.h"
#include "net.h"
#include "sound.h"
#include "youtube.h"

#define SAY(...) do { char l_[200]; int n_ = snprintf(l_, sizeof l_, __VA_ARGS__); n_ = write(1, l_, n_); (void)n_; } while (0)
extern void heap_check(void) __attribute__((weak));          /* heap-check.c, on the unit */
int sound_open(void) { return 0; }
void sound_close(void) {}
int sound_write(const int16_t s[SOUND_BLOCK * 2]) { (void)s; usleep(SOUND_BLOCK * 1000 / (SOUND_RATE / 1000)); return SOUND_OK; }
static int now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int)(t.tv_sec * 1000 + t.tv_nsec / 1000000); }

/* Do the locks lock? Without start_libc they do not on several processors. */
static pthread_mutex_t counting = PTHREAD_MUTEX_INITIALIZER;
static volatile int count;
static void *add(void *arg) { for (int i = 0; i < 300000; i++) { pthread_mutex_lock(&counting); count++; pthread_mutex_unlock(&counting); } return arg; }
static int locks(void)
{
    pthread_t t[4];
    for (int i = 0; i < 4; i++) pthread_create(t + i, 0, add, 0);
    for (int i = 0; i < 4; i++) pthread_join(t[i], 0);
    SAY("locks: %d of 1200000%s\n", count, count == 1200000 ? "" : " FAIL");
#ifdef __arm__
    extern void *dlsym(void *, const char *), *dlopen(const char *, int);
    unsigned *flags = dlsym(dlopen("libc.so.3", 1), "__cpu_flags");
    SAY("processor flags %x\n", flags ? *flags : 0xffffffffu);         /* 2: several processors */
#endif
    return count != 1200000;
}

static int test(int seconds, const char *file)
{
    static struct ui_result r[24];
    static const char *const words[] = {"музика", "Карпати", "борщ", "Київ", "football", "nature 4k", "новини", "cars"};
    int begun = now(), end = begun + seconds * 1000, n = 0, played = 0, failed = 0;
    if (getenv("MIBTUBE_CA")) net_certificates(getenv("MIBTUBE_CA"));
    media_resolve = yt_streams;
    if (locks()) return 1;
    static const int width[] = {854, 640, 426, 638, 850, 1278};
    for (int i = 0; i < 6; i++) {                           /* how far does the conversion write behind the picture? */
        int w = width[i], h = 480, size = w * h * 4, line = (w + 63) & ~63, most = 0;
        uint8_t *yuv = av_mallocz(line * h * 2), *to = av_malloc(size + 4096);
        memset(to, 0xa5, size + 4096);
        struct SwsContext *s = sws_getContext(w, h, AV_PIX_FMT_YUV420P, w, h, AV_PIX_FMT_BGRA, SWS_FAST_BILINEAR, 0, 0, 0);
        sws_scale(s, (const uint8_t *const[]){yuv, yuv + line * h, yuv + line * h * 3 / 2}, (int[]){line, line / 2, line / 2}, 0, h, (uint8_t *[]){to}, (int[]){w * 4});
        for (int k = 0; k < 4096; k++) if (to[size + k] != 0xa5) most = k + 1;
        SAY("width %d: %d bytes behind the picture, room for %d%s\n", w, most, MEDIA_SPARE, most > MEDIA_SPARE ? " FAIL" : "");
        sws_freeContext(s); av_free(yuv); av_free(to);
    }
    for (int k = 0; now() < end; k++) {
        if (!file && k % 3 == 0) {
            yt_search(words[k / 3 % 8], UI_WORDS);
            for (int i = 0; i < 400 && (n = yt_found(r, 24)) == UI_SEARCHING; i++) usleep(100000);
            if (n < 1) { SAY("search failed: %d\n", n); failed++; k--; usleep(500000); continue; }
        }
        for (int i = 0; !file && i < n; i++) yt_picture(r[i].path);
        const char *path = file ? file : r[k % n].path;
        media_open(path, 0); media_pause(0);
        int at = now(), most = k % 4 == 3 ? 150 * (k % 9) : 40000, w, h, pictures = 0;     /* some are closed while opening */
        while (now() - at < most && media_state() == MEDIA_OPENING) usleep(5000);
        for (int from = now(); media_state() == MEDIA_READY && now() - from < (heap_check ? 3500 : 1500); usleep(5000)) pictures += !!media_picture(0, &w, &h);
        SAY("%3d s %s state %d, %d pictures\n", (now() - begun) / 1000, path, media_state(), pictures);
        played += pictures > 0;
        media_close();
        if (heap_check) heap_check();
    }
    SAY("%d played, %d searches failed: END\n", played, failed);
    return !played;
}

#ifndef __arm__
int main(int argc, char **argv) { return test(argc > 1 ? atoi(argv[1]) : 40, argc > 2 ? argv[2] : 0); }
#else           /* the unit: no crt files */
#include "start.h"
extern void _exit(int);
__attribute__((used)) void start_c(unsigned *sp) { start_libc(sp); _exit(test(sp[0] > 1 ? atoi((char *)sp[2]) : 40, sp[0] > 2 ? (char *)sp[3] : 0)); }
__attribute__((naked, used)) void _start(void) { __asm__("mov r0, sp\n bic sp, sp, #7\n bl start_c\n"); }
#endif
