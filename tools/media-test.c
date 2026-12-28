/*
 * Tests src/media.c on a PC, without the unit. The sound device is a stand-in with the unit's three buffers.
 * The videos of sample-video.sh flash and beep at the same moment: this compares when each would be noticed.
 * usage: media-test FILE|ADDRESS [no-route]
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "media.h"
#include "net.h"
#include "sound.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static double until, beep[200], flash[200];
static int beeps, flashes, silent, routed = 1, loud;

int sound_open(void) { return 0; }
void sound_close(void) {}
int sound_write(const int16_t s[SOUND_BLOCK * 2])
{
    if (!routed) { usleep(10000); return SOUND_NO_ROUTE; }
    double t = now(), length = SOUND_BLOCK * 1e3 / SOUND_RATE;
    if (until < t) until = t;
    while (until - now() > (SOUND_BLOCKS - 1) * length) usleep(500);    /* a buffer becomes free */
    for (int i = 0; i < SOUND_BLOCK; i++) {
        if (abs(s[2 * i]) > 3000) {
            if (silent > 4800 && beeps < 200) beep[beeps++] = until + i * 1e3 / SOUND_RATE;
            silent = 0; loud++;
        } else silent++;
    }
    until += length;
    return SOUND_OK;
}

static void run(int ms)
{
    static int white;
    for (double end = now() + ms; now() < end; usleep(2000)) {
        int w, h;
        const uint8_t *p = media_picture(0, &w, &h);
        if (!p) continue;
        int is = p[(h / 8 * w + w / 8) * 4 + 1] > 200;
        if (is && !white && flashes < 200) flash[flashes++] = now();
        white = is;
    }
}

static void opened(void) { while (media_state() == MEDIA_OPENING) usleep(1000); }
/* after a jump: until the network has brought enough */
static void run(int ms);
static void arrived(void) { run(20); for (int i = 0; i < 400 && media_loading(); i++) run(20); }
static int failed;
static void check(int ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); failed += !ok; }

int main(int argc, char **argv)
{
    struct media_info info;
    setvbuf(stdout, 0, _IONBF, 0);
    if (getenv("CA")) net_certificates(getenv("CA"));
    if ((net_is_url(argv[1]) || !strncmp(argv[1], "hls:", 4))) info = (struct media_info){"", 60, 640, 360, 1};
    else check(!media_probe(argv[1], &info), "probe");
    printf("      %dx%d, %d s, sound %d\n", info.width, info.height, info.seconds, info.sound);
    check(info.seconds == 60, "length");
    check(media_probe("/etc/passwd", &info) < 0 && media_probe("/nothing", &info) < 0, "not a video");
    media_open("/etc/passwd", 0); opened(); check(media_state() == MEDIA_FAILED, "a wrong file is reported"); media_close();
    media_open(argv[1], 0); opened();
    check(media_state() == MEDIA_READY && abs(media_length() - 60000) < 200, "open");
    run(400); check(media_position() == 0, "starts paused");
    routed = 0; media_pause(0); run(300); routed = 1;          /* the route comes a little late */
    if (argc > 2) routed = 0;
    run(6000);
    int at = media_position();
    /* 300 + 6000 ms, less the 1500 ms that media.c waits for a route before it goes on alone */
    if (argc > 2) { check(at > 4500 && at < 5100, "without a route the time still runs"); media_close(); return failed; }
    check(at > 5700 && at < 6300, "plays in real time");
    double worst = 0; int n = 0;
    for (int i = 0; i < flashes; i++) for (int k = 0; k < beeps; k++) {
        double d = flash[i] - beep[k];
        if (d < 400 && d > -400) { printf("      picture %+.0f ms\n", d); n++; if (d < 0) d = -d; if (d > worst) worst = d; }
    }
    check(n >= 5 && worst < 25, "picture and sound together (25 ms)");
    media_pause(1); int p1 = media_position(); run(500); check(media_position() == p1, "pause holds the position");
    media_pause(0); run(1000); check(media_position() > p1 + 800 && media_position() < p1 + 1100, "goes on after the pause");
    media_seek(30000); arrived(); run(1500); at = media_position(); check(at > 30900 && at < 31600, "seek forward"); printf("      at %d\n", at);
    media_pause(1); media_seek(10000); run(500); check(media_position() == 10000, "seek while paused");
    media_pause(0); arrived(); flashes = beeps = n = 0; worst = 0; run(3500);
    for (int i = 0; i < flashes; i++) for (int k = 0; k < beeps; k++) {
        double d = flash[i] - beep[k];
        if (d < 400 && d > -400) { printf("      picture %+.0f ms\n", d); n++; if (d < 0) d = -d; if (d > worst) worst = d; }
    }
    check(n >= 3 && worst < 25, "still together after the seek");
    media_seek(info.seconds * 1000 - 1500); arrived(); run(3500); check(media_state() == MEDIA_ENDED, "ends"); printf("      at %d\n", media_position());
    media_seek(0); arrived(); run(1000); check(media_state() == MEDIA_READY && media_position() > 700, "again from the beginning");
    for (int i = 0; i < 12; i++) { media_seek(rand() % 60000); run(rand() % 120); }
    arrived(); run(1000); check(media_position() > 500, "many quick seeks");
    media_close();
    media_open(argv[1], 20000); opened(); media_pause(0); arrived(); run(1000); at = media_position();
    check(at > 20400 && at < 21600, "opened in the middle"); printf("      at %d\n", at); media_close();
    for (int i = 0; i < 8; i++) { media_open(argv[1], 0); if (i & 1) { media_pause(0); run(i * 30); } media_close(); }
    check(1, "opened and closed 8 times");
    printf("%s\n", failed ? "FAILED" : "ALL OK");
    return failed;
}
