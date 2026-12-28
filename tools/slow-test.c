/* Plays with a decoder that is too slow (SLOW_US): the picture must stay near the sound.   usage: slow-test FILE MOST_MS */
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include "media.h"
#include "sound.h"
int sound_open(void) { return 0; }
void sound_close(void) {}
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
int sound_write(const int16_t s[SOUND_BLOCK * 2])
{
    static double until;
    (void)s;
    double t = now(), length = SOUND_BLOCK * 1e3 / SOUND_RATE;
    if (until < t) until = t;
    while (until - now() > (SOUND_BLOCKS - 1) * length) usleep(500);
    until += length;
    return SOUND_OK;
}
int main(int argc, char **argv)
{
    int w, h, pictures = 0, longest = 0, moved = 0, most = argc > 2 ? atoi(argv[2]) : 3000;
    double from = now(), last;
    if (argc < 2) return 2;
    media_open(argv[1], 0); media_pause(0);
    while (media_state() == MEDIA_OPENING) usleep(1000);
    last = now();
    for (int k = 0; now() - from < 25000 && media_state() == MEDIA_READY; k++) {
        if (media_picture(0, &w, &h)) { int gap = (int)(now() - last); if (gap > longest) longest = gap; last = now(); pictures++; }
        if (k % 2500 == 2499) media_report();
        usleep(1000);
    }
    moved = media_position();
    media_close();
    int bad = pictures < 100 || moved < 20000 || longest > most;
    printf("%d pictures in %d ms, longest without a new one %d ms\n%s\n", pictures, moved, longest, bad ? "FAILED" : "ok");
    return bad;
}
