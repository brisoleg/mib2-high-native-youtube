/* Asks YouTube for real, on a PC.   usage: yt-test WORDS OUT_DIR   Then the first video's addresses go to OUT_DIR/addresses. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "net.h"
#include "json.h"
#include "youtube.h"
static int failed;
static void check(int ok, const char *what) { printf("%s  %s\n", ok ? "ok  " : "FAIL", what); failed += !ok; }

static int rest(struct net_file *f) { static uint8_t b[65536]; int all = 0, n; while ((n = net_read(f, b, sizeof b)) > 0) all += n; return n ? -1 : all; }

static void damaged_json(void)          /* must not read behind the end: run with address checks */
{
    static const char text[] = "{\"a\":[1,{\"b\\\"c\":\"x\\u0457\\ud83d\\ude00\"},[],{}],\"n\":\"123\",\"t\":true,\"runs\":[{\"text\":\"A\"},{\"text\":\"B\"}]}";
    char out[64];
    check(json_string(json_at(text, "a.1.b\\\"c"), out, 64) == 7 && !strcmp(out, "xї😀"), "json: letters");
    check(json_string(json_at(text, "a.1.b\\\"c"), out, 6) == 3, "json: no half letters");
    check(json_number(json_at(text, "n")) == 123 && json_true(json_at(text, "t")) && !json_at(text, "a.9") && !json_at(text, "x.y"), "json: values");
    check(json_label(text, out, 64) == 2 && !strcmp(out, "AB"), "json: runs");
    for (int i = 0; i < 200000; i++) {
        size_t n = rand() % sizeof text;
        char *p = malloc(n + 1);
        memcpy(p, text, n); p[n] = 0;
        for (int k = rand() % 4; k > 0 && n; k--) p[rand() % n] = "{}[]\",:\\u1a "[rand() % 12];
        json_end(p); json_string(json_at(p, "a.1.b\\\"c"), out, 1 + rand() % 60); json_label(p, out, 1 + rand() % 60); json_number(json_at(p, "n"));
        free(p);
    }
    check(1, "json: 200000 damaged texts");
}

int main(int argc, char **argv)
{
    static struct ui_result r[24];
    static char addresses[8192];
    volatile int stop = 0;
    char name[500];
    int n;
    if (argc < 3) return 2;
    damaged_json();
    yt_start(); yt_search("a search that is forgotten", UI_WORDS); yt_search(argv[1], UI_WORDS);
    for (int i = 0; i < 150 && (n = yt_found(r, 24)) == UI_SEARCHING; i++) usleep(100000);
    check(n > 5, "search");
    for (int i = 0; i < n; i++) printf("      %s %5d  %s | %s\n", r[i].path, r[i].seconds, r[i].title, r[i].channel);
    static char next[UI_NEXT]; static struct ui_result r2[48];
    check(yt_next(next, sizeof next) > 100, "there is a next page");
    yt_more(next, UI_WORDS);
    int n2; for (int i = 0; i < 150 && (n2 = yt_found(r2, 48)) == UI_SEARCHING; i++) usleep(100000);
    int new = 0; for (int i = 0; i < n2; i++) { new++; for (int k = 0; k < n; k++) if (!strcmp(r[k].path, r2[i].path)) { new--; break; } }
    printf("      next page: %d videos, %d of them new\n", n2, new); check(new > 5, "the next page");
    struct ui_channel c[2];
    char id[28]; strcpy(id, r[0].owner); check(strlen(id) == 24, "the number of a channel");
    for (int way = 0; way < 2; way++) {                         /* by its number, and by one of its videos */
        yt_search(way ? r[0].path : id, UI_CHANNEL);
        for (int i = 0; i < 150 && (n2 = yt_found(r2, 48)) == UI_SEARCHING; i++) usleep(100000);
        yt_channel(c + way);
        printf("      %d videos of %s | %s | %s\n", n2, c[way].name, c[way].about, c[way].id);
        int good = n2 > 0; for (int i = 0; i < n2; i++) good &= !strcmp(r2[i].owner, id) && !strcmp(r2[i].channel, c[way].name) && r2[i].seconds > 0 && r2[i].about[0];
        check(good && !strcmp(c[way].id, id) && *c[way].about, way ? "the channel of a video" : "the videos of a channel");
    }
    if (n2 >= 30 && yt_next(next, sizeof next)) {
        static struct ui_result r3[48]; int n3, other = 0;
        yt_more(next, UI_CHANNEL);
        for (int i = 0; i < 150 && (n3 = yt_found(r3, 48)) == UI_SEARCHING; i++) usleep(100000);
        for (int i = 0; i < n3; i++) { other++; for (int k = 0; k < n2; k++) if (!strcmp(r3[i].path, r2[k].path)) { other--; break; } }
        printf("      next page: %d videos, %d new; %s\n", n3, other, yt_next(next, sizeof next) ? "there is more" : "the end");
        check(other > 5 && !strcmp(r3[0].channel, c[0].name), "the next videos of a channel");
    }
    yt_search("UCBR8-60-B28hp2BmDPdntcQ", UI_CHANNEL);          /* a large one, YouTube's own: page after page */
    int pages = 0, all = 0;
    for (;;) {
        for (int i = 0; i < 150 && (n2 = yt_found(r2, 48)) == UI_SEARCHING; i++) usleep(100000);
        if (n2 > 0) { pages++; all += n2; }
        if (n2 <= 0 || pages == 5 || !yt_next(next, sizeof next)) break;
        yt_more(next, UI_CHANNEL);
    }
    printf("      %d pages, %d videos\n", pages, all); check(pages == 5 && all > 100, "a long channel goes on");
    const uint32_t *round = 0; for (int k = 0; k < 60 && !(round = yt_picture(c[0].face)); k++) usleep(100000);
    check(round != 0, "the face of the channel");
    char by[32]; snprintf(by, sizeof by, "by:%s", r[0].path);
    const uint32_t *a = 0, *b = 0; for (int k = 0; k < 80 && !(a && b); k++) { a = yt_picture(id); b = yt_picture(by); usleep(100000); }
    check(a && b && round && !memcmp(a, b, UI_FACE * UI_FACE * 4) && !yt_picture("by:yt:../../../etc") && !yt_picture("UC\"aaaaaaaaaaaaaaaaaaaaa"), "the face by the number of the channel, and by a video");
    yt_search("UCaaaaaaaaaaaaaaaaaaaaaa", UI_CHANNEL); for (int i = 0; i < 150 && (n2 = yt_found(r2, 48)) == UI_SEARCHING; i++) usleep(100000);
    check(n2 <= 0, "a channel that does not exist");
    int faces = 0, have = 0;
    for (int i = 0; i < n; i++) faces += r[i].face[0] != 0;
    int got = 0;
    for (int k = 0; k < 100 && got < n; k++) { got = 0; for (int i = 0; i < n; i++) got += !!yt_picture(r[i].path); usleep(100000); }
    check(got == n, "pictures");
    for (int k = 0; k < 100 && have < faces; k++) { have = 0; for (int i = 0; i < n; i++) have += r[i].face[0] && yt_picture(r[i].face); usleep(100000); }
    check(faces > n / 2 && have == faces, "faces of the channels");
    for (int i = 0; i < n && i < 4; i++) {
        const uint32_t *p = yt_picture(r[i].path);
        snprintf(name, sizeof name, "%s/%d.ppm", argv[2], i);
        FILE *f = fopen(name, "wb");
        fprintf(f, "P6 %d %d 255\n", UI_PICTURE_W, UI_PICTURE_H);
        for (int k = 0; p && k < UI_PICTURE_W * UI_PICTURE_H; k++) { unsigned c = p[k] >> 24 ? p[k] : 0xff00ff; fputc(c >> 16, f); fputc(c >> 8, f); fputc(c, f); }
        fclose(f);
    }
    check(yt_streams("yt:aaaaaaaaaaa", addresses, sizeof addresses, &stop) && *yt_reason(), "a video that does not exist"); printf("      %s\n", yt_reason());
    check(!yt_is("yt:../../../etc") && !yt_is("yt:aaaaaaaaaa\"") && yt_is("yt:aqz-KE-bpKQ"), "ids");
    int bad = yt_streams("yt:aqz-KE-bpKQ", addresses, sizeof addresses, &stop);
    check(!bad, "streams");
    struct ui_sound snd[40];
    const char *const wish[] = {"", "en", "uk", "xx"};
    for (int i = 0; i < 4; i++) {
        yt_sound(wish[i]);
        int k = yt_streams("yt:3HNGemcjRME", addresses, sizeof addresses, &stop) ? 0 : yt_sounds(snd, 40), right = 0;
        for (int j = 0; j < k; j++) if (snd[j].on) { printf("      \"%s\": %s, %s\n", wish[i], snd[j].code, snd[j].name); right = i == 1 ? !strncmp(snd[j].code, "en", 2) : snd[j].original; }
        check(right, "the language of the sound");
    }
    yt_sound("");
    if (yt_streams("yt:aqz-KE-bpKQ", addresses, sizeof addresses, &stop)) check(0, "streams again");
    check(!yt_sounds(snd, 40), "a video with one language");
    static uint32_t scene[UI_SCENE_W * UI_SCENE_H];
    int there = 0;
    for (int k = 0; k < 80 && !(there = yt_scene("yt:aqz-KE-bpKQ", 300000, scene)); k++) usleep(100000);
    check(there && !yt_scene("yt:aaaaaaaaaaa", 0, scene), "the picture of a place");
    snprintf(name, sizeof name, "%s/scene.ppm", argv[2]);
    FILE *s1 = fopen(name, "wb");
    fprintf(s1, "P6 %d %d 255\n", UI_SCENE_W, UI_SCENE_H);
    for (int k = 0; k < UI_SCENE_W * UI_SCENE_H; k++) { fputc(scene[k] >> 16, s1); fputc(scene[k] >> 8, s1); fputc(scene[k], s1); }
    fclose(s1);
    if (!bad) {                                 /* fast enough? A request that YouTube slows down gets 0.1 MB/s */
        static char video[4096]; static uint8_t b[65536];           /* and to the end? The last part of both */
        char *sound = strchr(addresses, ' ') + 5;
        struct timespec x, y;
        long long all = 0;
        snprintf(video, sizeof video, "%.*s", (int)strcspn(addresses + 4, " "), addresses + 4);
        struct net_file *f = net_open_list(sound);
        int length = net_length(f), at = net_part(f, length - 1);
        check(length > 630000 && at > 620000 && rest(f) > 100, "the end of the sound"); net_close(f);
        f = net_open_list(video); at = net_part(f, length - 1);
        check(at > 620000 && rest(f) > 100, "the end of the picture"); net_part(f, 0);
        clock_gettime(CLOCK_MONOTONIC, &x);
        while (all < 10 << 20 && (n = net_read(f, b, sizeof b)) > 0) all += n;
        clock_gettime(CLOCK_MONOTONIC, &y);
        double s = y.tv_sec - x.tv_sec + (y.tv_nsec - x.tv_nsec) / 1e9;
        printf("      %.1f MB in %.1f s\n", all / 1e6, s);
        check(all >= 10 << 20 && s < 15, "speed");
        /* a step back over a few parts, and one ahead into what is loaded: no new connection */
        int here = net_loaded(f), took[2];
        for (int k = 0; k < 2; k++) {
            clock_gettime(CLOCK_MONOTONIC, &x);
            int to = net_part(f, here - (k ? 6000 : 12000));
            n = net_read(f, b, 188);
            clock_gettime(CLOCK_MONOTONIC, &y);
            took[k] = (int)((y.tv_sec - x.tv_sec) * 1000 + (y.tv_nsec - x.tv_nsec) / 1000000);
            printf("      loaded to %d ms, a jump to %d ms: %d ms\n", here, to, took[k]);
            if (n < 1 || b[0] != 0x47) took[k] = 9999;
        }
        check(took[0] < 20 && took[1] < 20, "jumps inside of what is loaded");
        net_close(f);
    }
    snprintf(name, sizeof name, "%s/addresses", argv[2]);
    FILE *f = fopen(name, "w"); fputs(bad ? "" : addresses, f); fclose(f);
    printf("%s\n", failed ? "FAILED" : "ALL OK");
    return failed;
}
