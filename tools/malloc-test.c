/*
 * Is the unit's malloc safe with several threads? No other library is used.   usage: malloc-test MODE THREADS SECONDS
 * MODE: letters. s: up to 2 kB, m: up to 60 kB, l: up to 3 MB, r: realloc too, a: posix_memalign too, c: calloc too,
 * b: memalign without src/memalign.c; stops on the unit with t. t: often up to 8 bytes. h: now and then 16 MB. g: one large block that grows as an answer from the network does. n: threads that come and go. Every block is filled and compared.
 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define SAY(...) do { char l_[200]; int n_ = snprintf(l_, sizeof l_, __VA_ARGS__); n_ = write(1, l_, n_); (void)n_; } while (0)
extern void *memalign(size_t, size_t);
enum { BLOCKS = 64 };
static const char *mode;
static int end, broken, rounds[8];
static int now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (int)t.tv_sec; }
static int has(int c) { return strchr(mode, c) != 0; }
/* the places that are compared; not all of 16 MB */
static void fill(uint8_t *p, int mark, int size) { for (int i = 0; i < size; i += i < 64 || i > size - 65 ? 1 : 61) p[i] = (uint8_t)mark; }

static void *work(void *arg)
{
    int me = (int)(intptr_t)arg;
    unsigned seed = me * 7919 + 17 + rounds[me];
    struct { uint8_t *p; int size, mark; } b[BLOCKS] = {{0, 0, 0}};
    int left = has('n') ? 300 : 0x7fffffff;
    while (has('g') && now() < end && !broken) {
        size_t size = 0, room = 0, most = 100000 + (seed = seed * 1103515245 + 12345) % 2500000;
        uint8_t *p = 0;
        while (size < most) {
            if (size + 16385 > room) {
                uint8_t *q = realloc(p, room = has('d') ? (size + 16384) * 2 + 65536 : size + 16385);
                if (!q) { SAY("no memory\n"); return 0; }
                p = q;
            }
            memset(p + size, size >> 14 & 255, 16384); size += 16384;
            void *small = malloc(1 + (seed >> 7) % 900); if (!small) return 0;
            for (size_t i = 0; i < size; i += 16384) if (p[i] != (uint8_t)(i >> 14)) { broken = 1; SAY("thread %d: byte %d of %d is wrong\n", me, (int)i, (int)size); return 0; }
            free(small);
        }
        free(p); rounds[me]++;
    }
    while (!has('g') && now() < end && !broken && left--) {
        int k = (int)((seed = seed * 1103515245 + 12345) >> 16) & (BLOCKS - 1), kind = seed >> 8 & 15, most = 2048;
        if (has('m') && !(kind & 3)) most = 60000;
        if (has('l') && kind == 5) most = 3 << 20;
        if (has('h') && (seed >> 12 & 1023) == 7) most = 16 << 20;
        /* sizes and kinds must not hang together: memalign of 4 bytes was never asked for that way */
        if (has('t') && (seed >> 21 & 3) == 1) most = 8;
        kind = (seed = seed * 1103515245 + 12345) >> 17 & 15;
        int size = most > 4 << 20 ? most : 1 + (int)((seed >> 5) % most);
        if (b[k].p) {
            for (int i = 0; i < b[k].size; i += i < 64 || i > b[k].size - 65 ? 1 : 61)
                if (b[k].p[i] != (uint8_t)b[k].mark) { broken = 1; SAY("thread %d: a block of %d is overwritten at %d\n", me, b[k].size, i); return 0; }
            if (has('r') && kind & 1) {
                uint8_t *q = realloc(b[k].p, size);
                if (!q) return 0;
                b[k].p = q; b[k].size = size;
                fill(q, b[k].mark, size);
                continue;
            }
            free(b[k].p); b[k].p = 0;
        } else {
            void *p = 0;
            if (has('b') && kind & 2) p = memalign(kind & 4 ? 64 : 16, size);
            else if (has('a') && kind & 2) { if (posix_memalign(&p, kind & 4 ? 64 : 16, size)) p = 0; }
            else p = has('c') && kind & 4 ? calloc(1, size) : malloc(size);
            if (!p) { SAY("no memory\n"); return 0; }
            b[k].p = p; b[k].size = size; b[k].mark = seed >> 3 & 255; fill(p, b[k].mark, size);
        }
        rounds[me]++;
    }
    for (int k = 0; k < BLOCKS; k++) free(b[k].p);
    return 0;
}

static int test(const char *m, int threads, int seconds)
{
    pthread_t t[8];
    mode = m; end = now() + seconds;
    do {
        for (int i = 0; i < threads; i++) pthread_create(t + i, 0, work, (void *)(intptr_t)i);
        for (int i = 0; i < threads; i++) pthread_join(t[i], 0);
    } while (now() < end && !broken);
    int all = 0;
    for (int i = 0; i < threads; i++) all += rounds[i];
    SAY("%s, %d threads: %d rounds, %s\n", mode, threads, all, broken ? "BROKEN" : "ok");
    return broken;
}
#ifndef __arm__
int main(int argc, char **argv) { return argc > 3 ? test(argv[1], atoi(argv[2]), atoi(argv[3])) : 2; }
#else
extern void _exit(int);
__attribute__((used)) void start_c(unsigned *sp) { char **v = (char **)(sp + 1); _exit(sp[0] > 3 ? test(v[1], atoi(v[2]), atoi(v[3])) : 2); }
__attribute__((naked, used)) void _start(void) { __asm__("mov r0, sp\n bic sp, sp, #7\n bl start_c\n"); }
#endif
