/*
 * Asks YouTube's own web service (InnerTube) the way its apps do. No key, no account, no JavaScript:
 * the visionOS app gets a playlist (HLS) with H.264 and AAC. (It also gets plain addresses, but YouTube often refuses
 * them after the first minute: 403.) That this works is known from murat303/ytb-player and
 * LoganLieou/Tube-3DS; the code here is our own. It is not an official interface: YouTube may change it any day.
 * When that happens, compare CLIENT_* with yt-dlp's yt_dlp/extractor/youtube/_base.py.
 *
 * The lists of an account (For you, Subscriptions) are the television's: account.c asks for them.
 * One thread does the searches, three the pictures. yt_streams runs on the player's thread.
 */
#include <lvgl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "src/libs/tjpgd/tjpgd.h"
#include "account.h"
#include "json.h"
#include "net.h"
#include "priority.h"
#include "youtube.h"

#define LOG(...) do { char l_[200]; int n_ = snprintf(l_, sizeof l_, "mibtube: " __VA_ARGS__); \
                      n_ = write(1, l_, n_ < (int)sizeof l_ ? n_ : (int)sizeof l_ - 1); (void)n_; } while (0)
#define SERVICE "https://www.youtube.com/youtubei/v1/"
#define WEB_VERSION "2.20260708.00.00"
#define WEB_AGENT "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/138.0.0.0 Safari/537.36"
#define CLIENT_VERSION "1.02"
#define CLIENT_AGENT "Mozilla/5.0 (Macintosh; Intel Mac OS X 15_7_3) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/26.0 Safari/605.1.15"

enum { SLOTS = 80, FACES = 80, FOUND = 48, RETRY_S = 10 };
enum slot_state { FREE, WANTED, LOADING, READY, FAILED };

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER, visitor_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t work = PTHREAD_COND_INITIALIZER;
static struct slot { char key[200]; enum slot_state state; unsigned used; time_t since; uint32_t *pixels; } slot[SLOTS + FACES];
static unsigned uses;
static char words[256], visitor[256], reason[160];
static enum ui_list list_wanted;
static char next_page[UI_NEXT], page_wanted[UI_NEXT];                  /* how to go on with the list that was found; "": a new list */
static int started, searching, answer = UI_NO_ANSWER;       /* searching: raised for every new search */
static volatile int search_is_old;
static struct ui_result found[FOUND];
static struct ui_channel channel;                               /* under lock */
static int quality = 720;
static volatile int english;

static time_t seconds(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec; }

void yt_speak(int e) { __atomic_store_n(&english, e, __ATOMIC_RELAXED); }
/* In English without a country: YouTube goes by the address. */
const char *yt_place(void) { return __atomic_load_n(&english, __ATOMIC_RELAXED) ? "\"hl\":\"en\"" : "\"hl\":\"uk\",\"gl\":\"UA\""; }

int yt_is(const char *path)
{
    if (strncmp(path, "yt:", 3) || strlen(path) != 14) return 0;
    for (const char *p = path + 3; *p; p++)
        if (!((*p >= '0' && *p <= '9') || ((*p | 32) >= 'a' && (*p | 32) <= 'z') || *p == '-' || *p == '_')) return 0;
    return 1;
}

static int is_channel(const char *id) { return !strncmp(id, "UC", 2) && strlen(id) == 24 && strspn(id, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") == 24; }

/* ---- the service ---- */
/* only: the one part of the answer that is wanted, or NULL for all of it */
static char *ask_part(void **session, int as_app, const char *what, const char *who, const char *fields, const char *only, const volatile int *stop)
{
    char address[128], known[300] = "", header[320] = "", mask[240] = "", *body;
    size_t room = strlen(fields) + 1200;
    body = malloc(room);
    if (!body) return 0;
    if (*who) {
        snprintf(known, sizeof known, ",\"visitorData\":\"%s\"", who);
        snprintf(header, sizeof header, "X-Goog-Visitor-Id: %s", who);
    }
    if (only) snprintf(mask, sizeof mask, "X-Goog-FieldMask: %s", only);
    snprintf(address, sizeof address, SERVICE "%s?prettyPrint=false", what);
    if (as_app)
        snprintf(body, room, "{\"context\":{\"client\":{\"clientName\":\"VISIONOS\",\"clientVersion\":\"" CLIENT_VERSION "\","
                 "\"deviceMake\":\"Apple\",\"deviceModel\":\"RealityDevice17,1\",\"osName\":\"visionOS\",\"osVersion\":\"26.5.23O471\","
                 "\"userAgent\":\"" CLIENT_AGENT "\",%s%s}}%s}", yt_place(), known, fields);
    else
        snprintf(body, room, "{\"context\":{\"client\":{\"clientName\":\"WEB\",\"clientVersion\":\"" WEB_VERSION "\",%s%s}}%s}",
                 yt_place(), known, fields);
    const char *const headers[] = {
        "Content-Type: application/json", "Origin: https://www.youtube.com",
        as_app ? "User-Agent: " CLIENT_AGENT : "User-Agent: " WEB_AGENT,
        as_app ? "X-YouTube-Client-Name: 101" : "X-YouTube-Client-Name: 1",
        as_app ? "X-YouTube-Client-Version: " CLIENT_VERSION : "X-YouTube-Client-Version: " WEB_VERSION,
        *who ? header : only ? mask : 0, *who && only ? mask : 0, 0};
    char *text = net_fetch(session, address, headers, body, 0, stop);
    free(body);
    return text;
}

static char *ask(void **session, int as_app, const char *what, const char *who, const char *fields, const volatile int *stop) { return ask_part(session, as_app, what, who, fields, 0, stop); }

/* An anonymous number YouTube gives to every new browser; without it the streams are refused. */
static void get_visitor(void **session, char out[256], const volatile int *stop)
{
    pthread_mutex_lock(&visitor_lock);
    if (!visitor[0]) {
        char *text = ask(session, 0, "visitor_id", "", "", stop);
        json_string(json_at(text, "responseContext.visitorData"), visitor, sizeof visitor);
        if (strpbrk(visitor, "\"\\\r\n")) visitor[0] = 0;       /* goes into a header and into JSON as it is */
        free(text);
    }
    strcpy(out, visitor);
    pthread_mutex_unlock(&visitor_lock);
}

/* ---- search ---- */
static int clock_seconds(const char *p)                 /* "1:02:43" */
{
    int all = 0, part = 0;
    for (; *p; p++) {
        if (*p == ':') { all = (all + part) * 60; part = 0; }
        else if (*p >= '0' && *p <= '9') part = part * 10 + *p - '0';
        else return 0;
    }
    return all + part;
}

static void add_part(char *about, int size, const char *part)
{
    int n = (int)strlen(about);
    if (*part && n + (int)strlen(part) + 4 < size) snprintf(about + n, size - n, "%s%s", n ? " · " : "", part);
}

static int is_avatar(const char *url);
static void small_face(char *url);

static int read_results(const char *text, struct ui_result *to, int most)
{
    int n = 0;
    /* a quote inside a string is written \", so this can only be the name of a member */
    for (const char *p = text; n < most && (p = strstr(p, "\"videoRenderer\":{")); ) {
        p += 16;
        struct ui_result *r = to + n;
        char id[13], part[120];                         /* one longer than an id: yt_is refuses what was cut */
        memset(r, 0, sizeof *r);
        json_string(json_at(p, "videoId"), id, sizeof id);
        snprintf(r->path, sizeof r->path, "yt:%s", id);
        json_label(json_at(p, "title"), r->title, sizeof r->title);
        json_label(json_at(p, "lengthText"), part, sizeof part);
        r->seconds = clock_seconds(part);
        json_label(json_at(p, "ownerText"), r->channel, sizeof r->channel);
        json_string(json_at(p, "channelThumbnailSupportedRenderers.channelThumbnailWithLinkRenderer.thumbnail.thumbnails.0.url"), r->face, sizeof r->face);
        if (!is_avatar(r->face)) r->face[0] = 0;
        json_string(json_at(p, "ownerText.runs.0.navigationEndpoint.browseEndpoint.browseId"), r->owner, sizeof r->owner);
        if (!is_channel(r->owner)) r->owner[0] = 0;
        json_label(json_at(p, "shortViewCountText"), part, sizeof part); add_part(r->about, sizeof r->about, part);
        json_label(json_at(p, "publishedTimeText"), part, sizeof part); add_part(r->about, sizeof r->about, part);
        int twice = 0;
        for (int i = 0; i < n; i++) twice |= !strcmp(to[i].path, r->path);
        if (yt_is(r->path) && r->title[0] && r->seconds > 0 && !twice) n++;     /* no length: live */
        if (!(p = json_end(p))) break;
    }
    return n;
}

/* The text of one part of a line under a title: {"content"} in the new form, {"simpleText"} or {"runs"} in the old. */
static void part_of(const char *p, char *out, int size) { if (json_string(json_at(p, "content"), out, size) < 0) json_label(p, out, size); }

/* What to ask for the page after this one: it stands behind all that is on it. "": this was the last */
static void read_next(const char *text, int tv, char *to, int size)
{
    const char *const mark = tv ? "\"nextContinuationData\":{" : "\"continuationItemRenderer\":{", *last = 0;
    for (const char *p = text; (p = strstr(p, mark)); p++) last = p;
    *to = 0;
    if (last && json_string(json_at(last + strlen(mark) - 1, tv ? "continuation" : "continuationEndpoint.continuationCommand.token"), to, size) >= size - 8) *to = 0;
    if (strpbrk(to, "\"\\\r\n")) *to = 0;                       /* goes into JSON as it is; cut off it is worth nothing */
}

/* What the television gets: lockupViewModel, or tileRenderer in its older form. No shorts, no lives, no playlists.
 * of: all are of this channel, and the lines under the titles do not name it. Or NULL. */
static int read_tv(const char *text, struct ui_result *to, int most, const struct ui_channel *of)
{
    static const char new_form[] = "\"lockupViewModel\":{", old_form[] = "\"tileRenderer\":{";
    int n = 0;
    for (const char *p = text, *a, *b; n < most; ) {
        a = strstr(p, new_form); b = strstr(p, old_form);
        int is_new = a && (!b || a < b);
        if (!(p = is_new ? a : b)) break;
        p += is_new ? sizeof new_form - 2 : sizeof old_form - 2;
        struct ui_result *r = to + n;
        char id[13], part[120];
        int first = !of;
        memset(r, 0, sizeof *r);
        json_string(json_at(p, is_new ? "rendererContext.commandContext.onTap.innertubeCommand.watchEndpoint.videoId" : "onSelectCommand.watchEndpoint.videoId"), id, sizeof id);
        snprintf(r->path, sizeof r->path, "yt:%s", id);
        const char *end = json_end(p), *whose = end ? strstr(p, "\"browseId\":\"UC") : 0;     /* in the menu of the card: "go to the channel" */
        if (whose && whose < end) json_string(whose + 11, r->owner, sizeof r->owner);
        if (!is_channel(r->owner)) r->owner[0] = 0;
        if (of) { strcpy(r->channel, of->name); strcpy(r->face, of->face); strcpy(r->owner, of->id); }
        part_of(json_at(p, is_new ? "metadata.lockupMetadataViewModel.title" : "metadata.tileMetadataRenderer.title"), r->title, sizeof r->title);
        for (const char *o = json_first(json_at(p, is_new ? "contentImage.thumbnailViewModel.overlays" : "header.tileHeaderRenderer.thumbnailOverlays")); o; o = json_next(o)) {
            if (is_new) for (const char *g = json_first(json_at(o, "thumbnailBottomOverlayViewModel.badges")); g && !r->seconds; g = json_next(g)) {
                json_string(json_at(g, "thumbnailBadgeViewModel.text"), part, sizeof part); r->seconds = clock_seconds(part);
            } else if (!r->seconds) { json_label(json_at(o, "thumbnailOverlayTimeStatusRenderer.text"), part, sizeof part); r->seconds = clock_seconds(part); }
        }
        /* the first text under the title is the channel, then come the views and the day */
        for (const char *row = json_first(json_at(p, is_new ? "metadata.lockupMetadataViewModel.metadata.contentMetadataViewModel.metadataRows" : "metadata.tileMetadataRenderer.lines")); row; row = json_next(row))
            for (const char *i = json_first(json_at(row, is_new ? "metadataParts" : "lineRenderer.items")); i; i = json_next(i)) {
                part_of(json_at(i, is_new ? "text" : "lineItemRenderer.text"), part, sizeof part);
                if (!part[strspn(part, " ")] || !strcmp(part + strspn(part, " "), "•") || !strcmp(part, " • ")) continue;
                if (first) { snprintf(r->channel, sizeof r->channel, "%.*s", (int)sizeof r->channel - 1, part); first = 0; } else add_part(r->about, sizeof r->about, part);
            }
        int twice = 0;
        for (int i = 0; i < n; i++) twice |= !strcmp(to[i].path, r->path);
        if (yt_is(r->path) && r->title[0] && r->seconds > 0 && !twice) n++;
    }
    return n;
}

static int do_account(void **session, enum ui_list what, const char *page, struct ui_result *to, char next[UI_NEXT])
{
    static const char *const place[3][2] = {{"FEwhat_to_watch", "default"}, {"FEsubscriptions", 0}, {"FEhistory", 0}};      /* two names of the first page */
    const char *const *name = place[what - UI_FOR_YOU];
    int n = UI_NO_ANSWER;
    for (int i = 0; i < 2 && n <= 0 && name[i]; i++) {
        static char fields[UI_NEXT + 100];
        snprintf(fields, sizeof fields, ",\"%s\":\"%s\"", *page ? "continuation" : "browseId", *page ? page : name[i]);
        char *text = account_ask(session, "browse", fields, &search_is_old);
        if (!text) break;
        if (json_end(text)) { n = read_tv(text, to, FOUND, 0); read_next(text, 1, next, UI_NEXT); }
        free(text);
        if (*page || *next) break;
    }
    return n;
}

/* The videos of a channel, newest first. what: its number, or a video of it (the lists of the account do not tell the number). */
static int do_channel(void **session, const char *what, const char *page, struct ui_result *to, char next[UI_NEXT])
{
    static struct ui_channel now;                               /* the next pages do not say again whose they are */
    static char fields[UI_NEXT + 100];
    char who[256], *text;
    get_visitor(session, who, &search_is_old);
    if (*page) snprintf(fields, sizeof fields, ",\"continuation\":\"%s\"", page);
    else {
        memset(&now, 0, sizeof now);
        if (yt_is(what)) {
            snprintf(fields, sizeof fields, ",\"videoId\":\"%s\"", what + 3);
            if (!(text = ask(session, 0, "player", who, fields, &search_is_old))) return UI_NO_ANSWER;
            json_string(json_at(text, "videoDetails.channelId"), now.id, sizeof now.id);
            free(text);
        } else if (is_channel(what)) strcpy(now.id, what);
        if (!is_channel(now.id)) { LOG("youtube: whose video is it?\n"); return 0; }
        snprintf(fields, sizeof fields, ",\"browseId\":\"%s\",\"params\":\"EgZ2aWRlb3PyBgQKAjoA\"", now.id);      /* its page "Videos" */
    }
    if (!(text = ask(session, 0, "browse", who, fields, &search_is_old))) return UI_NO_ANSWER;
    if (!json_end(text)) { free(text); return UI_NO_ANSWER; }
    const char *grid = strstr(text, "\"richGridRenderer\":{"), *last = 0;
    if (!*page) {
        const char *about = json_at(text, "metadata.channelMetadataRenderer");
        char part[120];
        json_string(json_at(about, "title"), now.name, sizeof now.name);
        json_string(json_at(about, "avatar.thumbnails.0.url"), now.face, sizeof now.face);
        small_face(now.face);
        for (const char *row = json_first(json_at(text, "header.pageHeaderRenderer.content.pageHeaderViewModel.metadata.contentMetadataViewModel.metadataRows")); row; row = json_next(row))
            for (const char *i = json_first(json_at(row, "metadataParts")); i; i = json_next(i)) {
                part_of(json_at(i, "text"), part, sizeof part);
                if (*part != '@') add_part(now.about, sizeof now.about, part);         /* subscribers, videos */
            }
    }
    int n = read_tv(text, to, FOUND, *page || grid ? &now : 0);     /* no page "Videos": this is the first one, with those of others too */
    /* other parts of the page can be continued too: only the end of the list itself counts */
    for (const char *i = json_first(*page ? json_at(text, "onResponseReceivedActions.0.appendContinuationItemsAction.continuationItems") : grid ? json_at(grid + 19, "contents") : 0); i; i = json_next(i)) last = i;
    if (json_string(json_at(last, "continuationItemRenderer.continuationEndpoint.continuationCommand.token"), next, UI_NEXT) >= UI_NEXT - 8 || strpbrk(next, "\"\\\r\n")) *next = 0;
    free(text);
    pthread_mutex_lock(&lock); channel = now; pthread_mutex_unlock(&lock);
    return n;
}

static int do_search(void **session, const char *what, int fresh, const char *page, struct ui_result *to, char next[UI_NEXT])
{
    static char fields[UI_NEXT + 100];
    char who[256];
    /* only videos; fresh: of this week, 4 to 20 minutes long */
    snprintf(fields, sizeof fields, ",\"params\":\"%s\",\"query\":\"", fresh ? "EgYIAxABGAM=" : "EgIQAQ==");
    int n = (int)strlen(fields);
    for (const char *p = what; *p && n < 1200; p++) {
        if ((unsigned char)*p < ' ') continue;
        if (*p == '"' || *p == '\\') fields[n++] = '\\';
        fields[n++] = *p;
    }
    strcpy(fields + n, "\"");
    if (*page) snprintf(fields, sizeof fields, ",\"continuation\":\"%s\"", page);
    get_visitor(session, who, &search_is_old);
    char *text = ask(session, 0, "search", who, fields, &search_is_old);
    if (!text) return UI_NO_ANSWER;
    n = json_end(text) ? read_results(text, to, FOUND) : UI_NO_ANSWER;
    read_next(text, 0, next, UI_NEXT);
    free(text);
    return n;
}

/* ---- pictures ---- */
struct jpeg { const uint8_t *data; size_t left; uint8_t *rgb; int w, h; };

static size_t jpeg_in(JDEC *d, uint8_t *to, size_t n)
{
    struct jpeg *j = d->device;
    if (n > j->left) n = j->left;
    if (to) memcpy(to, j->data, n);
    j->data += n; j->left -= n;
    return n;
}

static int jpeg_out(JDEC *d, void *pixels, JRECT *r)
{
    struct jpeg *j = d->device;
    int w = r->right - r->left + 1;
    const uint8_t *from = pixels;
    for (int y = r->top; y <= r->bottom; y++, from += w * 3)
        if (y < j->h && r->right < j->w) memcpy(j->rgb + (y * j->w + r->left) * 3, from, w * 3);
    return 1;
}

static int unpack(const uint8_t *data, int size, struct jpeg *j)        /* 0: done, free j->rgb */
{
    uint8_t pool[8192] __attribute__((aligned(8)));
    JDEC d;
    *j = (struct jpeg){data, size, 0, 0, 0};
    if (jd_prepare(&d, jpeg_in, pool, sizeof pool, j) != JDR_OK || d.width < 16 || d.height < 16 || d.width > 1280 || d.height > 1280) return -1;
    j->w = d.width; j->h = d.height;
    if (!(j->rgb = calloc(j->w * j->h, 3))) return -1;
    if (jd_decomp(&d, jpeg_out, 0) == JDR_OK) return 0;
    free(j->rgb);
    return -1;
}

/* Fills W x H from a part of a picture (w x h, `line` pixels from one line to the next): cut where the shape differs, round corners. */
static void fit(const uint8_t *rgb, int line, int w, int h, uint32_t *to, int W, int H, int round)
{
    int step = w * H < W * h ? w * 65536 / W : h * 65536 / H;           /* source pixels per pixel, 16.16 */
    int left = (w * 65536 - step * W) / 2, top = (h * 65536 - step * H) / 2;
    for (int y = 0; y < H; y++) {
        int sy = top + y * step + step / 2 - 32768;
        if (sy < 0) sy = 0;
        int y0 = sy >> 16, y1 = y0 + 1 < h ? y0 + 1 : y0, fy = sy >> 8 & 255;
        for (int x = 0; x < W; x++) {
            int sx = left + x * step + step / 2 - 32768;
            if (sx < 0) sx = 0;
            int x0 = sx >> 16, x1 = x0 + 1 < w ? x0 + 1 : x0, fx = sx >> 8 & 255, c[3];
            const uint8_t *a = rgb + y0 * line * 3, *b = rgb + y1 * line * 3;
            for (int i = 0; i < 3; i++)
                c[i] = ((a[x0 * 3 + i] * (256 - fx) + a[x1 * 3 + i] * fx) * (256 - fy) +
                        (b[x0 * 3 + i] * (256 - fx) + b[x1 * 3 + i] * fx) * fy) >> 16;
            int dx = x < round ? round - 1 - x : x >= W - round ? x - (W - round) : -1;
            int dy = y < round ? round - 1 - y : y >= H - round ? y - (H - round) : -1, alpha = 255;
            if (dx >= 0 && dy >= 0) {                   /* in a corner: how much of 4 x 4 points lies in the circle */
                int in = 0;
                for (int k = 0; k < 16; k++) {
                    int px = dx * 8 + (k & 3) * 2 + 1, py = dy * 8 + (k >> 2) * 2 + 1;
                    in += px * px + py * py <= round * round * 64;
                }
                alpha = in * 255 / 16;
            }
            to[y * W + x] = (uint32_t)alpha << 24 | (uint32_t)c[2] << 16 | c[1] << 8 | c[0];    /* LVGL's tjpgd gives B, G, R */
        }
    }
}

/* key: "yt:" and an id, or for a channel's round picture its address, the number of the channel, or "by:" and the path of one
 * of its videos. The two kinds have their own slots. */
static const uint32_t *picture(const char *key, int from, int to)
{
    const uint32_t *pixels = 0;
    pthread_mutex_lock(&lock);
    struct slot *s = 0, *oldest = 0;
    for (int i = from; i < to && !s; i++) {
        if (slot[i].state != FREE && !strcmp(slot[i].key, key)) s = slot + i;
        else if (slot[i].state != LOADING && (!oldest || slot[i].used < oldest->used)) oldest = slot + i;
    }
    if (!s && (s = oldest)) { strcpy(s->key, key); s->state = WANTED; pthread_cond_broadcast(&work); }
    if (s) {
        s->used = ++uses;
        if (s->state == FAILED && seconds() - s->since >= RETRY_S) { s->state = WANTED; pthread_cond_broadcast(&work); }
        if (s->state == READY) pixels = s->pixels;
    }
    pthread_mutex_unlock(&lock);
    return pixels;
}

static int is_avatar(const char *url)
{
    return !strncmp(url, "https://yt3.", 12) && strlen(url) < sizeof slot->key && strlen(url) == strcspn(url, " \t\r\n\"\\");
}

static void small_face(char *url)                               /* 900 pixels are offered, 88 are enough */
{
    char *size = strstr(url, "=s900-");
    if (size) { memmove(size + 4, size + 5, strlen(size + 5) + 1); memcpy(size, "=s88", 4); }
    if (!is_avatar(url)) url[0] = 0;
}

static int is_by(const char *key) { return !strncmp(key, "by:", 3) && yt_is(key + 3); }

/* The lists of the account have no round pictures. YouTube is asked for the address alone: 200 to 800 bytes. */
static void find_face(void **session, const char *key, char *to, int size)
{
    char fields[80], *text;
    int by = is_by(key);
    to[0] = 0;
    snprintf(fields, sizeof fields, by ? ",\"videoId\":\"%.11s\"" : ",\"browseId\":\"%.24s\"", by ? key + 6 : key);
    text = ask_part(session, 0, by ? "next" : "browse", "", fields, by ? "contents.twoColumnWatchNextResults.results.results.contents.videoSecondaryInfoRenderer.owner.videoOwnerRenderer.thumbnail"
                                                                      : "metadata.channelMetadataRenderer.avatar", 0);
    const char *list = by ? 0 : json_at(text, "metadata.channelMetadataRenderer.avatar.thumbnails.0.url");
    if (by) for (const char *i = json_first(json_at(text, "contents.twoColumnWatchNextResults.results.results.contents")); i && !list; i = json_next(i))
        list = json_at(i, "videoSecondaryInfoRenderer.owner.videoOwnerRenderer.thumbnail.thumbnails.1.url");
    json_string(list, to, size);
    small_face(to);
    free(text);
}

const uint32_t *yt_picture(const char *key)
{
    return yt_is(key) ? picture(key, 0, SLOTS) : is_avatar(key) || is_channel(key) || is_by(key) ? picture(key, SLOTS, SLOTS + FACES) : 0;
}

/* The small pictures YouTube shows while one looks for a place in the video: sheets of many. From the last yt_streams. */
static struct {
    char path[16], address[1200];                       /* with $M where the number of the sheet goes */
    int w, h, count, columns, lines, every;             /* every: ms */
} board;
enum { SHEETS = 4 };
static struct sheet { char path[16]; int number; enum slot_state state; unsigned used; uint8_t *rgb; int w, h; } sheet[SHEETS];

static int append(char *to, int size, const char *part, int n)
{
    int have = (int)strlen(to);
    if (have + n >= size) return -1;
    memcpy(to + have, part, n); to[have + n] = 0;
    return 0;
}

/* "ADDRESS|w#h#count#columns#lines#ms#name#signature|...": the largest that is not wider than 320 */
static void read_board(const char *path, const char *spec)
{
    const char *base = spec, *level = strchr(spec, '|');
    int base_length = level ? (int)(level - base) : 0, number = 0, best = 0;
    pthread_mutex_lock(&lock);
    board.path[0] = 0;
    for (; level; level = strchr(level, '|'), number++) {
        int v[6];
        const char *p = ++level;
        char index[16];
        for (int i = 0; i < 6; i++) { v[i] = atoi(p); p += strcspn(p, "#|"); if (*p == '#') p++; }
        int name = (int)strcspn(p, "#|"), sign = p[name] == '#' ? (int)strcspn(p + name + 1, "#|") : 0;
        if (v[0] < 16 || v[0] > 320 || v[1] < 16 || v[1] > 320 || v[2] < 1 || v[3] < 1 || v[3] > 10 || v[4] < 1 || v[4] > 10 || v[5] < 1 || !sign || v[0] <= best) continue;
        board.address[0] = 0;
        int bad = 0;
        for (const char *b = base; b < base + base_length && !bad;) {
            int n = (int)strcspn(b, "$");
            if (n > base + base_length - b) n = (int)(base + base_length - b);
            bad |= append(board.address, sizeof board.address, b, n);
            if ((b += n) >= base + base_length) break;
            if (b[1] == 'L') { snprintf(index, sizeof index, "%d", number); bad |= append(board.address, sizeof board.address, index, (int)strlen(index)); }
            else if (b[1] == 'N') bad |= append(board.address, sizeof board.address, p, name);
            else bad |= append(board.address, sizeof board.address, b, 2);
            b += 2;
        }
        bad |= append(board.address, sizeof board.address, "&sigh=", 6) | append(board.address, sizeof board.address, p + name + 1, sign);
        if (bad || strncmp(board.address, "https://i.ytimg.com/", 20) || board.address[strcspn(board.address, " \t\r\n\"")]) continue;
        best = v[0];
        board.w = v[0]; board.h = v[1]; board.count = v[2]; board.columns = v[3]; board.lines = v[4]; board.every = v[5];
    }
    if (best) snprintf(board.path, sizeof board.path, "%s", path);
    pthread_mutex_unlock(&lock);
}

int yt_scene(const char *path, int ms, uint32_t *to)
{
    int found = 0;
    pthread_mutex_lock(&lock);
    if (board.path[0] && !strcmp(board.path, path)) {
        int at = ms / board.every, all = board.columns * board.lines;
        if (at >= board.count) at = board.count - 1;
        if (at < 0) at = 0;
        struct sheet *s = 0, *oldest = 0;
        for (int i = 0; i < SHEETS && !s; i++) {
            if (sheet[i].state != FREE && sheet[i].number == at / all && !strcmp(sheet[i].path, path)) s = sheet + i;
            else if (sheet[i].state != LOADING && (!oldest || sheet[i].used < oldest->used)) oldest = sheet + i;
        }
        if (!s && (s = oldest)) {
            free(s->rgb);
            strcpy(s->path, path);
            s->rgb = 0; s->number = at / all; s->state = WANTED;
            pthread_cond_broadcast(&work);
        }
        if (s) s->used = ++uses;
        int x = at % all % board.columns * board.w, y = at % all / board.columns * board.h;
        if (s && s->state == READY && x + board.w <= s->w && y + board.h <= s->h) {
            fit(s->rgb + (y * s->w + x) * 3, s->w, board.w, board.h, to, UI_SCENE_W, UI_SCENE_H, 10);
            found = 1;
        }
    }
    pthread_mutex_unlock(&lock);
    return found;
}

/* ---- the threads ---- */
/* With the lock held; gives it back while it waits for the network. 0: there was nothing to do */
static int load_sheet(void **session)
{
    struct sheet *s = 0;
    char address[1220];
    for (int i = 0; i < SHEETS; i++) if (sheet[i].state == WANTED && (!s || sheet[i].used > s->used)) s = sheet + i;
    if (!s) return 0;
    if (strcmp(s->path, board.path)) { s->state = FREE; return 1; }
    s->state = LOADING;
    const char *place = strstr(board.address, "$M");
    if (place) snprintf(address, sizeof address, "%.*s%d%s", (int)(place - board.address), board.address, s->number, place + 2);
    else strcpy(address, board.address);
    pthread_mutex_unlock(&lock);
    int size = 0;
    struct jpeg j;
    uint8_t *data = (uint8_t *)net_fetch(session, address, 0, 0, &size, 0);
    int bad = !data || unpack(data, size, &j);
    free(data);
    pthread_mutex_lock(&lock);
    if (!bad) { s->rgb = j.rgb; s->w = j.w; s->h = j.h; }
    s->state = bad ? FAILED : READY;
    return 1;
}

static void *load_pictures(void *arg)
{
    void *session = 0;
    (void)arg;
    run_at(IN_BACKGROUND);
    pthread_mutex_lock(&lock);
    for (;;) {
        struct slot *s = 0;
        if (load_sheet(&session)) continue;
        for (int i = 0; i < SLOTS + FACES && (i != SLOTS || !s); i++)           /* the round ones later */
            if (slot[i].state == WANTED && (!s || slot[i].used < s->used)) s = slot + i;
        if (!s) { pthread_cond_wait(&work, &lock); continue; }
        char address[sizeof s->key + 40];
        int size = 0, face = s >= slot + SLOTS, w = face ? UI_FACE : UI_PICTURE_W, h = face ? UI_FACE : UI_PICTURE_H;
        struct jpeg j;
        s->state = LOADING;
        if (face) strcpy(address, s->key);         /* as long as it is LOADING nobody else changes the key */
        else snprintf(address, sizeof address, "https://i.ytimg.com/vi/%s/hqdefault.jpg", s->key + 3);
        pthread_mutex_unlock(&lock);
        if (face && !is_avatar(s->key)) find_face(&session, s->key, address, sizeof s->key);
        uint8_t *data = *address ? (uint8_t *)net_fetch(&session, address, 0, 0, &size, 0) : 0;
        if (data && !s->pixels) s->pixels = malloc(w * h * 4);
        int bad = !data || !s->pixels || unpack(data, size, &j);
        if (!bad) { fit(j.rgb, j.w, j.w, j.h, s->pixels, w, h, face ? UI_FACE / 2 : 14); free(j.rgb); }
        free(data);
        pthread_mutex_lock(&lock);
        s->state = bad ? FAILED : READY;
        s->since = seconds();
    }
    return 0;
}

static void *search(void *arg)
{
    static struct ui_result list[FOUND];
    static char page[sizeof page_wanted], next[sizeof next_page];
    void *session = 0;
    int done = 0;
    (void)arg;
    run_at(IN_BACKGROUND);
    pthread_mutex_lock(&lock);
    for (;;) {
        if (searching == done) { pthread_cond_wait(&work, &lock); continue; }
        char what[sizeof words];
        int number = searching;
        enum ui_list from = list_wanted;
        strcpy(what, words); strcpy(page, page_wanted); next[0] = 0;
        __atomic_store_n(&search_is_old, 0, __ATOMIC_RELAXED);
        pthread_mutex_unlock(&lock);
        time_t begun = seconds();
        int n = from == UI_CHANNEL ? do_channel(&session, what, page, list, next) : from >= UI_FOR_YOU ? do_account(&session, from, page, list, next) : do_search(&session, what, from == UI_THIS_WEEK, page, list, next);
        pthread_mutex_lock(&lock);
        done = number;
        if (number != searching) continue;
        LOG("youtube: %s%s: %d videos, %d s%s\n", *page ? "more " : "", from == UI_FOR_YOU ? "for you" : from == UI_SUBSCRIPTIONS ? "subscriptions" : from == UI_WATCHED ? "history" : from == UI_CHANNEL ? "channel" : "search", n, (int)(seconds() - begun), *next ? "" : ", the end");
        memcpy(found, list, sizeof found); strcpy(next_page, next);
        answer = n;
    }
    return 0;
}

static int run_thread(void *(*what)(void *))
{
    pthread_t t;
    pthread_attr_t a;
    pthread_attr_init(&a); pthread_attr_setstacksize(&a, 256 * 1024);
    int bad = pthread_create(&t, &a, what, 0);
    pthread_attr_destroy(&a);
    return !bad;
}

void yt_start(void) { started = run_thread(search); for (int i = 0; i < 3; i++) run_thread(load_pictures); }

static void look_up(const char *what, const char *page, enum ui_list from)
{
    pthread_mutex_lock(&lock);
    snprintf(words, sizeof words, "%s", what);
    snprintf(page_wanted, sizeof page_wanted, "%s", page);
    list_wanted = from;
    searching++; __atomic_store_n(&search_is_old, 1, __ATOMIC_RELAXED);
    answer = started ? UI_SEARCHING : UI_NO_ANSWER;
    pthread_cond_broadcast(&work);
    pthread_mutex_unlock(&lock);
}

void yt_search(const char *what, enum ui_list from) { look_up(what, "", from); }
void yt_more(const char *next, enum ui_list from) { look_up("", next, from); }

int yt_next(char *to, int size)
{
    pthread_mutex_lock(&lock);
    int n = snprintf(to, size, "%s", next_page);
    pthread_mutex_unlock(&lock);
    if (n >= size) n = to[0] = 0;
    return n;
}

int yt_found(struct ui_result *to, int most)
{
    pthread_mutex_lock(&lock);
    int n = answer;
    if (n > most) n = most;
    if (n > 0) memcpy(to, found, n * sizeof *to);
    pthread_mutex_unlock(&lock);
    return n;
}

void yt_channel(struct ui_channel *to) { pthread_mutex_lock(&lock); *to = channel; pthread_mutex_unlock(&lock); }

int yt_quality(int height) { if (height) quality = height; return quality; }
const char *yt_reason(void) { return reason; }

/* ---- streams ---- */
/* A value from a line of the playlist: NAME=VALUE or NAME="VALUE", after a ',' or ':'. */
static int attribute(const char *line, const char *name, char *out, int size)
{
    size_t n = strlen(name), length = strcspn(line, "\r\n");
    int quoted = 0;
    out[0] = 0;
    for (size_t i = 1; i + n + 1 < length; i++) {
        if (line[i] == '"') quoted = !quoted;
        if (quoted || (line[i - 1] != ',' && line[i - 1] != ':') || strncmp(line + i, name, n) || line[i + n] != '=') continue;
        const char *v = line + i + n + 1;
        int k = 0, q = *v == '"';
        for (v += q; *v && *v != '\r' && *v != '\n' && *v != (q ? '"' : ',') && k < size - 1; ) out[k++] = *v++;
        out[k] = 0;
        return k;
    }
    return 0;
}

static const char *next_line(const char *p) { p += strcspn(p, "\n"); return *p ? p + 1 : 0; }

enum { SOUNDS = 40 };
static struct ui_sound sounds[SOUNDS];                          /* under lock, as the two below */
static int sound_count;
static char language[16];

void yt_sound(const char *l) { pthread_mutex_lock(&lock); snprintf(language, sizeof language, "%s", l); pthread_mutex_unlock(&lock); }

int yt_sounds(struct ui_sound *to, int most)
{
    pthread_mutex_lock(&lock);
    int n = sound_count < 2 ? 0 : sound_count < most ? sound_count : most;
    memcpy(to, sounds, n * sizeof *to);
    pthread_mutex_unlock(&lock);
    return n;
}

/* A track's name in the language of the menus. The playlist has only its own: "American English - dubbed-auto". */
static void name_sound(const char *player, const char *id, char *to, int size)
{
    char value[64];
    if (*id) for (const char *f = json_first(json_at(player, "streamingData.adaptiveFormats")); f; f = json_next(f))
        if (json_string(json_at(f, "audioTrack.id"), value, sizeof value) > 0 && !strcmp(value, id)) {
            if (json_string(json_at(f, "audioTrack.displayName"), value, sizeof value) > 0) snprintf(to, size, "%s", value);
            return;
        }
}

/* The sound of a group. Dubbed videos have several, and often none is DEFAULT: then the original is only told by its name. */
static int choose_sound(const char *text, const char *group, const char *player, char *to, int size)
{
    static struct ui_sound all[SOUNDS];                         /* only one video is opened at a time */
    char value[128], wish[16];
    int n = 0, best = -1, chosen = -1;
    pthread_mutex_lock(&lock); strcpy(wish, language); sound_count = 0; pthread_mutex_unlock(&lock);
    for (const char *p = text; p && n < SOUNDS; p = next_line(p)) {
        if (strncmp(p, "#EXT-X-MEDIA:", 13) || (attribute(p, "GROUP-ID", value, sizeof value), strcmp(value, group))) continue;
        struct ui_sound *s = all + n;
        memset(s, 0, sizeof *s);
        attribute(p, "LANGUAGE", s->code, sizeof s->code);
        attribute(p, "NAME", s->name, sizeof s->name);
        s->original = strstr(s->name, "- original") != 0;
        attribute(p, "DEFAULT", value, sizeof value);
        size_t w = strlen(wish);
        int score = 1 + (!strcmp(value, "YES") ? 2 : 0) + (s->original ? 4 : 0);
        if (w && !strcmp(s->code, wish)) score += 16;
        else if (w && !strncmp(s->code, wish, w) && s->code[w] == '-') score += 8;      /* "en" is also "en-US" */
        attribute(p, "YT-EXT-AUDIO-CONTENT-ID", value, sizeof value);
        name_sound(player, value, s->name, sizeof s->name);
        if (score > best) { best = score; chosen = n; attribute(p, "URI", to, size); }
        n++;
    }
    if (chosen < 0) return -1;
    all[chosen].on = 1;
    if (n > 1) LOG("youtube: %d languages, now %s\n", n, all[chosen].code);
    pthread_mutex_lock(&lock); memcpy(sounds, all, sizeof sounds); sound_count = n; pthread_mutex_unlock(&lock);
    return 0;
}

/* The list of lists: "hls:PICTURE hls:SOUND", the best picture that is not larger than wanted. 0: found */
static int choose(const char *text, const char *player, int wanted, int fast, char *to, int size)
{
    const char *video = 0;
    char group[32] = "", value[128], sound[4096] = "";
    int best = 0;
    for (const char *p = text; p; p = next_line(p)) {
        if (strncmp(p, "#EXT-X-STREAM-INF:", 18)) continue;
        attribute(p, "CODECS", value, sizeof value);
        if (!strstr(value, "avc1")) continue;
        int good_sound = !!strstr(value, "mp4a.40.2"), w, h, lines;
        attribute(p, "RESOLUTION", value, sizeof value);
        w = atoi(value); h = strchr(value, 'x') ? atoi(strchr(value, 'x') + 1) : 0; lines = w < h ? w : h;
        attribute(p, "FRAME-RATE", value, sizeof value);
        /* too large counts only when there is nothing else, the smallest first; so does more than 30 pictures a second */
        int rate = atoi(value), score = (lines > wanted ? 4000 - lines : 20000 + lines * 4) + (rate <= 30 && !fast ? 10000 : 0) + (rate > 30 ? 2 : 0) + good_sound;
        const char *address = next_line(p);
        if (lines < 16 || !address || !net_is_url(address) || score <= best) continue;
        best = score; video = address;
        attribute(p, "AUDIO", group, sizeof group);
    }
    if (!video) return -1;
    if (*group && choose_sound(text, group, player, sound, sizeof sound)) return -1;
    if (*group && !net_is_url(sound)) return -1;
    int length = (int)strcspn(video, "\r\n"), n = snprintf(to, size, "hls:%.*s%s%s", length, video, *group ? " hls:" : "", sound);
    return n < size && length < 4096 && !memchr(video, ' ', length) && !strchr(sound, ' ') ? 0 : -1;
}

int yt_streams(const char *path, char *addresses, int size, const volatile int *stop)
{
    void *session = 0;
    char who[256], fields[100], status[40] = "", list[4096];
    int bad = -1;
    reason[0] = 0;
    if (!yt_is(path)) return -1;
    snprintf(fields, sizeof fields, ",\"videoId\":\"%s\",\"contentCheckOk\":true,\"racyCheckOk\":true", path + 3);
    /* One visitor number for the whole run. When YouTube wants a sign-in or refuses it, that is its answer:
     * it is shown, and not asked again under another number. */
    get_visitor(&session, who, stop);
    char *text = ask(&session, 1, "player", who, fields, stop);
    if (text) {
        json_string(json_at(text, "playabilityStatus.status"), status, sizeof status);
        json_string(json_at(text, "playabilityStatus.reason"), reason, sizeof reason);
        char *spec = malloc(4096);
        if (spec && json_string(json_at(text, "storyboards.playerStoryboardSpecRenderer.spec"), spec, 4096) > 0) read_board(path, spec);
        free(spec);
        bad = strcmp(status, "OK") ? -1 : json_string(json_at(text, "streamingData.hlsManifestUrl"), list, sizeof list) > 0 ? 0 : -1;
        char *lists = 0;
        if (bad) LOG("youtube: %s: %s %s\n", path, status, reason);
        else bad = (lists = net_fetch(&session, list, 0, 0, 0, stop)) ? choose(lists, text, quality & ~1, quality & 1, addresses, size) : -1;
        free(lists); free(text);
    }
    net_end(&session);
    return bad;
}
