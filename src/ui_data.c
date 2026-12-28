/*
 * The videos the screens know, and what is kept over a restart: stars, history with the places reached, searches, settings.
 * One line of text for each, its fields between tabs. Newer versions may add fields at the end and lines of new kinds.
 */
#include <stdlib.h>
#include "ui_kit.h"

struct video video[FILES];
int videos, seen_count, recent_count;
short seen[SEEN + 1];
char recent[RECENT][256];
struct settings set = {1, 1, 0, 0, 0, 0};
static int dirty;
static uint32_t dirty_since;
enum { TEXT = 256 << 10, SOON_MS = 1500 };

int on_youtube(int v) { return !strncmp(video[v].path, "yt:", 3); }

static char *copy(char **to, const char *from) { char *begun = *to; size_t n = strlen(from) + 1; memcpy(begun, from, n); *to += n; return begun; }

/* Without pictograms, which the font does not have, and without the gaps they leave. */
static char *copy_title(char **to, const char *from)
{
    char *begun = *to, *o = begun;
    const unsigned char *p = (const unsigned char *)from;
    while (*p) {
        int n = *p >= 0xf0 ? 4 : *p >= 0xe0 ? 3 : *p >= 0xc0 ? 2 : 1, k = 1;
        while (k < n && (p[k] & 0xc0) == 0x80) k++;
        uint32_t c = n == 3 && k == 3 ? (uint32_t)(p[0] & 15) << 12 | (p[1] & 63) << 6 | (p[2] & 63) : 0;
        int sign = n == 4 || c == 0x200d || (c >= 0x2300 && c < 0x2400) || (c >= 0x2600 && c < 0x27c0) || (c >= 0x2b00 && c < 0x2c00) || (c >= 0xfe00 && c < 0xfe10);
        if (!sign && !(*p == ' ' && (o == begun || o[-1] == ' '))) { memcpy(o, p, k); o += k; }
        p += k;
    }
    while (o > begun && o[-1] == ' ') o--;
    if (o == begun) return copy(to, from);
    *o++ = 0; *to = o;
    return begun;
}

int ui_add_video(const char *path, const char *title, const char *channel, const char *about, const char *face, int seconds)
{
    static const uint32_t shade[] = {0x2f6f7e, 0x7b3f62, 0x31539a, 0x9a3b2c, 0x3f7f56, 0x8a6a2c};
    for (int v = 0; v < videos; v++) {
        if (strcmp(video[v].path, path)) continue;
        video[v].gone = 0;
        char *newer = *about && strcmp(video[v].about, about) ? lv_malloc(strlen(about) + 1) : NULL;
        if (newer) {                                            /* views and age grow old, or come in another language now */
            strcpy(newer, about);
            lv_free(video[v].newer);
            video[v].about = video[v].newer = newer;
        }
        return v;
    }
    char *text = videos < FILES ? lv_malloc(strlen(path) + strlen(title) + strlen(channel) + strlen(about) + strlen(face) + 5) : NULL;
    if (!text) return -1;
    struct video *n = video + videos;
    uint32_t sum = 0;
    for (const char *c = *channel ? channel : title; *c; c++) sum = sum * 31 + (unsigned char)*c;
    memset(n, 0, sizeof *n);
    n->path = copy(&text, path); n->title = copy_title(&text, title); n->channel = copy(&text, channel);
    n->about = copy(&text, about); n->face = copy(&text, face);
    n->seconds = seconds; n->shade = shade[sum % 6];
    return videos++;
}

int data_stars(void) { int n = 0; for (int v = 0; v < videos; v++) n += video[v].star; return n; }

void data_changed(void) { if (!dirty) dirty_since = lv_tick_get(); dirty = 1; }

void data_seen(int v)
{
    int i = 0;
    while (i < seen_count && seen[i] != v) i++;                 /* move to the front */
    if (i == seen_count && seen_count < SEEN) seen_count++;
    for (; i > 0; i--) seen[i] = seen[i - 1];
    seen[0] = (short)v;
    data_changed();
}

void data_searched(const char *words)
{
    int i = 0;
    char keep[256];
    lv_strlcpy(keep, words, sizeof keep);
    while (i < recent_count && strcmp(recent[i], keep)) i++;
    if (i == recent_count && recent_count < RECENT) recent_count++;
    if (i == RECENT) i--;
    for (; i > 0; i--) strcpy(recent[i], recent[i - 1]);
    strcpy(recent[0], keep);
    data_changed();
}

/* ---- text ---- */
static void field(char *out, int *n, const char *text)
{
    if (*n < TEXT - 1) out[(*n)++] = '\t';
    for (; *text && *n < TEXT - 1; text++) out[(*n)++] = (unsigned char)*text < ' ' ? ' ' : *text;
    out[*n] = 0;
}

static void number(char *out, int *n, int value) { char t[16]; lv_snprintf(t, sizeof t, "%d", value); field(out, n, t); }

static void begin(char *out, int *n, const char *kind) { int k = (int)strlen(kind); if (*n < TEXT - k - 2) { strcpy(out + *n, kind); *n += k; } }

static void end(char *out, int *n) { if (*n < TEXT - 1) out[(*n)++] = '\n'; out[*n] = 0; }

static void one_video(char *out, int *n, int v, int in_history)
{
    const struct video *f = video + v;
    begin(out, n, "video");
    number(out, n, in_history); number(out, n, f->star); number(out, n, f->at); number(out, n, f->seconds);
    field(out, n, f->path); field(out, n, f->title); field(out, n, f->channel); field(out, n, f->about); field(out, n, f->face); field(out, n, f->owner);
    end(out, n);
}

void data_save(void)
{
    static uint8_t done[FILES];
    char *out = lv_malloc(TEXT);
    int n = 0;
    dirty = 0;
    if (!out) return;
    memset(done, 0, sizeof done);
    begin(out, &n, "mibtube"); number(out, &n, 1); end(out, &n);
    begin(out, &n, "set"); number(out, &n, host->quality(0)); number(out, &n, set.autoplay); number(out, &n, set.resume);
    number(out, &n, set.fill); number(out, &n, set.counter); number(out, &n, set.language); number(out, &n, set.screens); end(out, &n);
    for (int i = 0; i < recent_count; i++) { begin(out, &n, "search"); field(out, &n, recent[i]); end(out, &n); }
    for (int i = 0; i < seen_count && n < TEXT - 2000; i++) { one_video(out, &n, seen[i], 1); done[seen[i]] = 1; }
    for (int v = 0; v < videos && n < TEXT - 2000; v++) if (video[v].star && !done[v]) one_video(out, &n, v, 0);
    host->save(out);
    lv_free(out);
}

void data_tick(void) { if (dirty && lv_tick_elaps(dirty_since) >= SOON_MS) data_save(); }

/* The next field of a line, cut out; "" when there is none. */
static char *next(char **line)
{
    char *p = *line, *tab;
    if (!p) return "";
    if ((tab = strchr(p, '\t'))) *tab++ = 0;
    *line = tab;
    return p;
}

void data_load(void)
{
    char *text = lv_malloc(TEXT), *after;
    int n = text ? host->load(text, TEXT - 1) : 0;
    if (n > 0) {
        text[n] = 0;
        for (char *p = text; p && *p; p = after) {
            if (!(after = strchr(p, '\n'))) break;              /* a line without an end is damaged */
            *after++ = 0;
            const char *kind = next(&p);
            if (!strcmp(kind, "set")) {
                int q = atoi(next(&p));
                for (int i = 0; i < 4; i++) if (q == qualities[i]) host->quality(q);
                set.autoplay = atoi(next(&p)) != 0; set.resume = atoi(next(&p)) != 0; set.fill = atoi(next(&p)) != 0; set.counter = atoi(next(&p)) != 0;
                set.language = atoi(next(&p)); if (set.language < 0 || set.language > 2) set.language = 0;
                set.screens = atoi(next(&p)); if (set.screens < 0 || set.screens > 2) set.screens = 0;
            } else if (!strcmp(kind, "search") && recent_count < RECENT) {
                const char *words = next(&p);
                if (*words) lv_strlcpy(recent[recent_count++], words, sizeof *recent);
            } else if (!strcmp(kind, "video")) {
                int history = atoi(next(&p)), star = atoi(next(&p)) != 0, at = atoi(next(&p)), seconds = atoi(next(&p)), before = videos;
                const char *path = next(&p), *title = next(&p), *channel = next(&p), *about = next(&p), *face = next(&p), *owner = next(&p);
                if (strncmp(path, "yt:", 3) && strncmp(path, "http", 4) && *path != '/') continue;
                int v = ui_add_video(path, title, channel, about, face, seconds);
                if (v < 0) break;
                if (v == before && *path == '/') video[v].gone = 1;         /* the unit's files have been looked for already */
                lv_strlcpy(video[v].owner, owner, sizeof video[v].owner);
                video[v].star = star; video[v].at = at > 0 ? at : 0;
                if (history && seen_count < SEEN) {
                    int twice = 0;
                    for (int i = 0; i < seen_count; i++) twice |= seen[i] == v;
                    if (!twice) seen[seen_count++] = (short)v;
                }
            }
        }
    }
    lv_free(text);
    dirty = 0;
}
