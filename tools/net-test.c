/* Tests src/net.c on a PC against tools/test-server.py.      usage: net-test FILE https://localhost:PORT CA_FILE */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "net.h"
static uint8_t *file; static long size; static const char *base, *name; static int failed;
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
static void check(int ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); failed += !ok; }
static struct net_file *get(const char *query) { char u[600]; snprintf(u, sizeof u, "%s/%s%s", base, name, query); return net_open(u); }
/* reads up to `most` bytes from `at` on; how many were right, -1: a wrong one or an error */
static long same(struct net_file *f, long at, long most)
{
    static uint8_t b[70000];
    long n = 0; int r;
    while (n < most && (r = net_read(f, b, most - n < 65536 ? (int)(most - n) : 65536)) != 0) {
        if (r < 0 || at + n + r > size || memcmp(b, file + at + n, r)) return -1;
        n += r;
    }
    return n;
}
static void whole(const char *query, const char *what)
{
    struct net_file *f = get(query);
    check(net_size(f) == size && same(f, 0, size + 1) == size, what); net_close(f);
}
static void refused(const char *url, const char *what)
{
    uint8_t b[16]; double t = now(); struct net_file *f = net_open(url);
    check(net_read(f, b, 16) < 0 && now() - t < 3000, what); net_close(f);
}
static int jumps(struct net_file *f, int count)
{
    for (int i = 0; i < count; i++) {
        long at = i & 1 ? rand() % size : (rand() % 3000000 + size / 3) % size, n = rand() % 200000;
        if (at + n > size) n = size - at;
        if (net_seek(f, at) != at || same(f, at, n) != n) { printf("      %ld+%ld\n", at, n); return 0; }
    }
    return 1;
}
static void *cancel(void *f) { usleep(300000); net_cancel(f); return 0; }

int main(int argc, char **argv)
{
    char u[600]; uint8_t b[16];
    if (argc < 4) return 2;
    setvbuf(stdout, 0, _IONBF, 0);
    FILE *in = fopen(argv[1], "rb"); fseek(in, 0, SEEK_END); size = ftell(in); rewind(in);
    file = malloc(size); if (fread(file, 1, size, in) != (size_t)size) return 2;
    base = argv[2]; name = strrchr(argv[1], '/') + 1;
    net_certificates("/etc/ssl/certs/ca-certificates.crt");
    snprintf(u, sizeof u, "%s/%s", base, name); refused(u, "an unknown authority is refused");
    net_certificates(argv[3]);
    snprintf(u, sizeof u, "https://127.0.0.1%s/%s", strrchr(base, ':'), name); refused(u, "a certificate for another name is refused");
    snprintf(u, sizeof u, "%s/nothing.mp4", base); refused(u, "404");
    refused("file:///etc/passwd", "only http and https");
    whole("", "the whole file");
    whole("?drop=3000000", "the whole file, the connection breaks again and again");
    snprintf(u, sizeof u, "%s/moved?to=%s", base, name);
    struct net_file *f = net_open(u); check(same(f, 0, size) == size, "redirected"); net_close(f);
    f = get("?drop=700000"); check(jumps(f, 25), "25 jumps while the connection keeps breaking"); net_close(f);
    f = get(""); check(jumps(f, 60), "60 jumps");
    check(net_seek(f, size) == size && net_read(f, b, 16) == 0, "to the end"); check(net_seek(f, 5) == 5 && same(f, 5, 1000) == 1000, "and back");
    net_close(f);
    f = get("?open=50000"); check(same(f, 0, size) == size, "a server that slows down requests without an end"); net_close(f);
    f = get("?nototal"); check(same(f, 0, size) == size && net_read(f, b, 16) == 0, "a server that does not tell the size"); net_close(f);
    f = get("?norange"); check(same(f, 0, 100000) == 100000, "a server without ranges, from the start");
    net_seek(f, size - 1000); check(net_read(f, b, 16) < 0, "but no jumps there"); net_close(f);
    f = get("?stall=100000"); pthread_t t; same(f, 0, 90000); pthread_create(&t, 0, cancel, f); double begun = now();
    while (net_read(f, b, 16) > 0) {}
    check(now() - begun < 600, "cancel ends the waiting"); pthread_join(t, 0); begun = now(); net_close(f);
    check(now() - begun < 1500, "close does not wait for the server"); printf("      %.0f ms\n", now() - begun);
    for (int i = 0; i < 20; i++) { f = get(""); usleep(rand() % 20000); net_close(f); }
    check(1, "opened and closed 20 times");
    printf("%s\n", failed ? "FAILED" : "ALL OK"); return failed;
}
