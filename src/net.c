/*
 * http(s) with the unit's own libcurl (7.46, OpenSSL 1.0.2h: TLS 1.2), loaded at run time.
 * One thread per file downloads into a ring. When the connection breaks, it goes on from the same byte.
 * Certificates are always checked. The unit may not know the time yet (1970): then the day this program was built
 * counts, or every certificate would look "not valid yet".
 */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "net.h"

#define LOG(...) do { char l_[200]; int n_ = snprintf(l_, sizeof l_, "mibtube: " __VA_ARGS__); \
                      n_ = write(1, l_, n_ < (int)sizeof l_ ? n_ : (int)sizeof l_ - 1); (void)n_; } while (0)
enum { RING = 16 << 20, KEEP = 6 << 20,         /* KEEP: already read, kept for steps back */
       PIECE = 4 << 20,                         /* YouTube slows a request for "all the rest" down to 100 kB/s */
       TRIES = 5 };
/* curl.h */
enum { WRITEDATA = 10001, URL = 10002, RANGE = 10007, ERRORBUFFER = 10010, USERAGENT = 10018, CAINFO = 10065,
       XFERINFODATA = 10057, WRITEFUNCTION = 20011, SSL_CTX_FUNCTION = 20108, XFERINFOFUNCTION = 20219,
       LOW_SPEED_LIMIT = 19, LOW_SPEED_TIME = 20, NOPROGRESS = 43, FAILONERROR = 45, FOLLOWLOCATION = 52,
       SSL_VERIFYPEER = 64, MAXREDIRS = 68, CONNECTTIMEOUT = 78, SSL_VERIFYHOST = 81, NOSIGNAL = 99,
       PROTOCOLS = 181, REDIR_PROTOCOLS = 182,
       POSTFIELDS = 10015, HEADERFUNCTION = 20079, HEADERDATA = 10029, HTTPHEADER = 10023, POST = 47, HTTPGET = 80, ACCEPT_ENCODING = 10102,
       SIZE_DOWNLOAD = 0x300008, TOTAL_TIME = 0x300003, NAMELOOKUP_TIME = 0x300004, APPCONNECT_TIME = 0x300021,
       RESPONSE_CODE = 0x200002, CONTENT_LENGTH = 0x30000f, HTTP_AND_HTTPS = 3 };
extern void *dlopen(const char *, int), *dlsym(void *, const char *);
#ifndef BUILD_TIME
#define BUILD_TIME 0
#endif

struct net_file {
    char url[4096];
    pthread_mutex_t lock;
    pthread_cond_t changed;
    pthread_t thread;
    uint8_t *ring;
    int64_t from, to, at;       /* the ring holds the bytes from..to of the file; the reader is at `at` */
    int64_t size;               /* -1: not known */
    int64_t wanted;             /* >= 0: the download shall go on from here */
    int answered, ended, failed, stop;
    int64_t begins, total;      /* Content-Range of the answer; only for the thread */
    int64_t base;               /* where the address that is loading now begins in the stream */
    int64_t skip;               /* a part from its beginning again: this much is there already */
    int is_list, parts, goal, now;      /* a playlist; goal: the part to go on with; now: the one that is loading */
    int64_t length;             /* ms */
    struct part { char *url; int at; int64_t begins; } *part;   /* at: ms; begins: its first byte in the ring's count, < 0: not loaded */
    char *list;
    void *curl;
};

static struct {
    void *(*init)(void);
    int (*setopt)(void *, int, ...), (*perform)(void *), (*getinfo)(void *, int, ...);
    void (*cleanup)(void *), (*free_list)(void *);
    void *(*append)(void *, const char *);
    void *(*get_param)(void *);                 /* OpenSSL */
    void (*set_time)(void *, time_t);
    int (*set_flags)(void *, unsigned long);
} c;
static char authorities[256] = "/etc/ssl/certs/ca-certificates.crt";

void net_certificates(const char *file) { snprintf(authorities, sizeof authorities, "%s", file); }

int net_is_url(const char *path) { return !strncmp(path, "http://", 7) || !strncmp(path, "https://", 8); }

static void *library(const char *const *name, int flags)
{
    void *l = 0;
    for (; *name && !l; name++) l = dlopen(*name, flags);
    return l;
}

/* OpenSSL 1.0.2 wants its locks from us when several threads use it. */
static pthread_mutex_t *ssl_lock;
static void lock_ssl(int mode, int n, const char *file, int line)
{
    (void)file; (void)line;
    if (mode & 1) pthread_mutex_lock(ssl_lock + n); else pthread_mutex_unlock(ssl_lock + n);
}

static int load_now(void)
{
    int state;
    void *curl = library((const char *const[]){"libcurl.so.2", "libcurl.so.4", 0}, 2 /* RTLD_NOW */);
    void *ssl = library((const char *const[]){"libssl.so.2", "libssl.so.3", 0}, 2);
    void *crypto = library((const char *const[]){"libcrypto.so.2", "libcrypto.so.3", 0}, 2);
    if (curl) {
        int (*global)(long) = dlsym(curl, "curl_global_init");
        c.init = dlsym(curl, "curl_easy_init"); c.setopt = dlsym(curl, "curl_easy_setopt");
        c.perform = dlsym(curl, "curl_easy_perform"); c.getinfo = dlsym(curl, "curl_easy_getinfo");
        c.cleanup = dlsym(curl, "curl_easy_cleanup");
        c.append = dlsym(curl, "curl_slist_append"); c.free_list = dlsym(curl, "curl_slist_free_all");
        if (global && global(3)) c.init = 0;
    }
    if (ssl) c.get_param = dlsym(ssl, "SSL_CTX_get0_param");
    if (crypto) { c.set_time = dlsym(crypto, "X509_VERIFY_PARAM_set_time"); c.set_flags = dlsym(crypto, "X509_VERIFY_PARAM_set_flags"); }
    if (crypto) {
        int (*locks)(void) = dlsym(crypto, "CRYPTO_num_locks");
        void (*set)(void (*)(int, int, const char *, int)) = dlsym(crypto, "CRYPTO_set_locking_callback");
        int n = locks && set ? locks() : 0;
        if (n > 0 && (ssl_lock = calloc(n, sizeof *ssl_lock))) {
            for (int i = 0; i < n; i++) pthread_mutex_init(ssl_lock + i, 0);
            set(lock_ssl);
        }
    }
    state = c.init && c.setopt && c.perform && c.getinfo && c.cleanup && c.append && c.free_list ? 1 : -1;
    if (state < 0) LOG("net: no libcurl\n");
    return state;
}

static int load(void)                           /* 1: ready, -1: missing */
{
    static pthread_mutex_t once = PTHREAD_MUTEX_INITIALIZER;
    static int state;
    pthread_mutex_lock(&once);
    if (!state) state = load_now();
    pthread_mutex_unlock(&once);
    return state;
}

static int prepare_checks(void *curl, void *context, void *arg)
{
    (void)curl; (void)arg;
    void *p = c.get_param ? c.get_param(context) : 0;
    if (!p) return 0;
    /* prefer our own list over the server's chain: OpenSSL 1.0.2 fails on chains with an expired old root otherwise */
    if (c.set_flags) c.set_flags(p, 0x8000);    /* X509_V_FLAG_TRUSTED_FIRST */
    if (c.set_time && (long long)time(0) < (long long)BUILD_TIME) c.set_time(p, BUILD_TIME);
    return 0;
}

/* Set by one thread, looked at by another in the middle of a transfer. */
static int stopped(const volatile int *stop) { return stop && __atomic_load_n(stop, __ATOMIC_RELAXED); }

/* What every connection needs. */
static void set_up(void *curl, char *error)
{
    c.setopt(curl, ERRORBUFFER, error);
    c.setopt(curl, NOPROGRESS, 0L);
    c.setopt(curl, USERAGENT, "MIBTube/1.0.0");
    c.setopt(curl, PROTOCOLS, (long)HTTP_AND_HTTPS); c.setopt(curl, REDIR_PROTOCOLS, (long)HTTP_AND_HTTPS);
    c.setopt(curl, FOLLOWLOCATION, 1L); c.setopt(curl, MAXREDIRS, 5L);
    c.setopt(curl, FAILONERROR, 1L); c.setopt(curl, NOSIGNAL, 1L);
    c.setopt(curl, CONNECTTIMEOUT, 15L); c.setopt(curl, LOW_SPEED_LIMIT, 1L); c.setopt(curl, LOW_SPEED_TIME, 20L);
    c.setopt(curl, SSL_VERIFYPEER, 1L); c.setopt(curl, SSL_VERIFYHOST, 2L); c.setopt(curl, CAINFO, authorities);
    c.setopt(curl, SSL_CTX_FUNCTION, prepare_checks);
}

/* The connection is only good while nobody wants another place. With the lock held. */
static int go_on(const struct net_file *f) { return !stopped(&f->stop) && f->wanted < 0; }

static int progress(void *file, long long a, long long b, long long d, long long e)
{
    struct net_file *f = file;
    (void)a; (void)b; (void)d; (void)e;
    pthread_mutex_lock(&f->lock);
    int stop = !go_on(f);
    pthread_mutex_unlock(&f->lock);
    return stop;
}

/* Content-Range: bytes 0-99/1000. Of the last answer when there are several (redirects). */
static size_t header(const char *data, size_t one, size_t count, void *file)
{
    static const char name[] = "content-range:";
    struct net_file *f = file;
    size_t n = one * count, i = 0;
    char line[100];
    if (n >= 5 && !memcmp(data, "HTTP/", 5)) f->begins = f->total = -1;
    while (i < n && name[i] && (data[i] | 32) == (name[i] | 32)) i++;
    if (name[i] || n - i >= sizeof line) return n;
    memcpy(line, data + i, n - i); line[n - i] = 0;
    const char *p = line + strspn(line, " "), *slash = strchr(line, '/');
    if (strncmp(p, "bytes ", 6) || !slash) return n;
    f->begins = strtoll(p + 6, 0, 10);
    f->total = slash[1] >= '0' && slash[1] <= '9' ? strtoll(slash + 1, 0, 10) : -1;
    return n;
}

/* The first bytes: does the server send what was asked for? */
static int answer(struct net_file *f)
{
    long code = 0;
    double length = -1;
    c.getinfo(f->curl, RESPONSE_CODE, &code);
    c.getinfo(f->curl, CONTENT_LENGTH, &length);
    int64_t offset = f->to - f->base;
    if (f->is_list && code == 200) f->skip = offset;            /* the parts do not know ranges */
    else if ((code != 206 || f->begins != offset) && !(code == 200 && offset == 0)) { LOG("net: answer %ld at %lld\n", code, (long long)f->to); return -1; }
    if (f->is_list) ;                                           /* nobody knows */
    else if (code == 206) f->size = f->total;
    else if (length >= 0) f->size = (int64_t)length;
    f->answered = 1;
    pthread_cond_broadcast(&f->changed);
    return 0;
}

static size_t received(const uint8_t *data, size_t one, size_t count, void *file)
{
    struct net_file *f = file;
    size_t left = one * count;
    pthread_mutex_lock(&f->lock);
    if (go_on(f) && f->answered < 1 && answer(f)) { f->failed = 1; pthread_cond_broadcast(&f->changed); }
    if (f->skip > 0) {
        size_t n = left < (size_t)f->skip ? left : (size_t)f->skip;
        data += n; left -= n; f->skip -= n;
    }
    while (left && !f->failed && go_on(f)) {
        int64_t oldest = f->at - KEEP > f->from ? f->at - KEEP : f->from;       /* what may be overwritten ends here */
        int64_t room = oldest + RING - f->to;
        if (room <= 0) { pthread_cond_wait(&f->changed, &f->lock); continue; }
        size_t n = left < (size_t)room ? left : (size_t)room, place = (size_t)(f->to % RING);
        if (n > RING - place) n = RING - place;
        memcpy(f->ring + place, data, n);
        data += n; left -= n; f->to += n;
        if (f->to - f->from > RING) f->from = f->to - RING;
        pthread_cond_broadcast(&f->changed);
    }
    pthread_mutex_unlock(&f->lock);
    return left ? 0 : one * count;
}

/* The playlist: "#EXTINF:SECONDS," and the address after it. On the downloading thread. 0: done */
static int read_list(struct net_file *f)
{
    double at = 0, length = 0;
    int room = 0;
    char *text = net_fetch(&f->curl, f->url, 0, 0, 0, &f->stop), *next;
    struct part *part = 0;
    int parts = 0;
    for (char *line = text; line; line = next) {
        if ((next = strchr(line, '\n'))) *next++ = 0;
        line[strcspn(line, "\r")] = 0;
        if (!strncmp(line, "#EXTINF:", 8)) length = strtod(line + 8, 0);
        if (!net_is_url(line)) continue;
        if (parts == room) {
            struct part *more = realloc(part, (room += 512) * sizeof *part);
            if (!more) break;
            part = more;
        }
        part[parts++] = (struct part){line, (int)(at * 1000 + 0.5), -1};
        at += length;
    }
    pthread_mutex_lock(&f->lock);
    f->list = text; f->part = part; f->parts = parts; f->length = (int64_t)(at * 1000 + 0.5);
    if (!parts) f->failed = 1;
    pthread_cond_broadcast(&f->changed);
    pthread_mutex_unlock(&f->lock);
    return parts ? 0 : -1;
}

static void *download(void *file)
{
    struct net_file *f = file;
    char range[32], error[256];
    int tries = 0;
    if (f->is_list && read_list(f)) return 0;
    c.setopt(f->curl, URL, f->url); c.setopt(f->curl, ACCEPT_ENCODING, (void *)0);
    c.setopt(f->curl, WRITEFUNCTION, received); c.setopt(f->curl, WRITEDATA, f);
    c.setopt(f->curl, HEADERFUNCTION, header); c.setopt(f->curl, HEADERDATA, f);
    c.setopt(f->curl, XFERINFOFUNCTION, progress); c.setopt(f->curl, XFERINFODATA, f);
    set_up(f->curl, error);
    pthread_mutex_lock(&f->lock);
    while (!f->stop) {
        if (f->wanted >= 0) {
            f->from = f->to = f->at = f->wanted; f->wanted = -1; f->now = f->goal; f->base = 0; f->failed = 0; tries = 0;
            f->ended = f->size >= 0 && f->at >= f->size;
            for (int i = 0; i < f->parts; i++) f->part[i].begins = -1;
            pthread_cond_broadcast(&f->changed);
        }
        if (f->ended || f->failed) { pthread_cond_wait(&f->changed, &f->lock); continue; }
        int64_t begun = f->to;
        f->answered = -1; f->begins = f->total = -1;
        f->skip = 0;
        snprintf(range, sizeof range, "%lld-%lld", (long long)begun, (long long)begun + PIECE - 1);
        if (f->is_list) { f->part[f->now].begins = f->base; c.setopt(f->curl, URL, f->part[f->now].url); }
        pthread_mutex_unlock(&f->lock);
        error[0] = 0;
        c.setopt(f->curl, RANGE, f->is_list ? (char *)0 : range);
        int r = c.perform(f->curl);
        long code = 0;
        c.getinfo(f->curl, RESPONSE_CODE, &code);
        pthread_mutex_lock(&f->lock);
        if (!go_on(f) || f->failed) continue;
        if (f->to > begun) tries = 0;
        if (!r && f->is_list) {                                 /* the next part */
            f->base = f->to;
            if (++f->now >= f->parts) { f->ended = 1; f->size = f->to; pthread_cond_broadcast(&f->changed); }
            continue;
        }
        if (!r && code == 206 && f->to == begun + PIECE && f->to != f->size) continue;          /* the next piece */
        if ((!r && (f->size < 0 || f->to >= f->size)) || (code == 416 && f->size < 0)) { f->ended = 1; if (f->size < 0) f->size = f->to; }
        else {
            LOG("net: %s (%d, %ld) at %lld\n", error[0] ? error : "broken off", r, code, (long long)f->to);
            /* 4xx, an unknown authority, a wrong name: asking again does not help */
            if (code >= 400 && code < 500) f->failed = 1;
            else if (r == 51 || r == 60 || r == 77 || r == 1 || r == 3 || ++tries >= TRIES) f->failed = 1;
            else for (int i = 0; i < 10 * tries && go_on(f); i++) {
                pthread_mutex_unlock(&f->lock); usleep(100000); pthread_mutex_lock(&f->lock);
            }
        }
        pthread_cond_broadcast(&f->changed);
    }
    pthread_mutex_unlock(&f->lock);
    c.setopt(f->curl, ERRORBUFFER, (void *)0);                  /* it ends with this thread, the connection does not */
    return 0;
}

static struct net_file *open_one(const char *url, int is_list)
{
    pthread_attr_t a;
    if (load() < 0 || strlen(url) >= sizeof((struct net_file *)0)->url) return 0;
    struct net_file *f = calloc(1, sizeof *f);
    if (!f) return 0;
    strcpy(f->url, url);
    f->size = f->wanted = -1; f->is_list = is_list;
    if (!(f->ring = malloc(RING)) || !(f->curl = c.init())) { free(f->ring); free(f); return 0; }
    pthread_mutex_init(&f->lock, 0); pthread_cond_init(&f->changed, 0);
    pthread_attr_init(&a); pthread_attr_setstacksize(&a, 256 * 1024);
    int r = pthread_create(&f->thread, &a, download, f);
    pthread_attr_destroy(&a);
    if (r) { c.cleanup(f->curl); free(f->ring); free(f); return 0; }
    return f;
}

struct net_file *net_open(const char *url) { return open_one(url, 0); }
struct net_file *net_open_list(const char *url) { return open_one(url, 1); }

int net_length(struct net_file *f)
{
    pthread_mutex_lock(&f->lock);
    while (!f->stop && !f->failed && !f->parts) pthread_cond_wait(&f->changed, &f->lock);
    int ms = f->stop || !f->parts ? -1 : (int)f->length;
    pthread_mutex_unlock(&f->lock);
    return ms;
}

int net_part(struct net_file *f, int ms)
{
    if (net_length(f) < 0) return -1;
    pthread_mutex_lock(&f->lock);
    int k = 0;
    while (k + 1 < f->parts && f->part[k + 1].at <= ms) k++;
    const struct part *p = f->part + k;
    if (f->wanted < 0 && !f->failed && p->begins >= f->from && p->begins <= f->to) f->at = p->begins;      /* still here */
    else { f->goal = k; f->wanted = 0; f->size = -1; }
    pthread_cond_broadcast(&f->changed);
    pthread_mutex_unlock(&f->lock);
    return p->at;
}

int64_t net_tell(struct net_file *f)
{
    pthread_mutex_lock(&f->lock);
    int64_t at = f->wanted >= 0 ? f->wanted : f->at;
    pthread_mutex_unlock(&f->lock);
    return at;
}

int net_loaded(struct net_file *f)
{
    pthread_mutex_lock(&f->lock);
    int ms = !f->parts || f->wanted >= 0 ? 0 : f->now < f->parts ? f->part[f->now].at : (int)f->length;
    pthread_mutex_unlock(&f->lock);
    return ms;
}

int net_read(struct net_file *f, uint8_t *to, int size)
{
    pthread_mutex_lock(&f->lock);
    while (!f->stop && !f->failed && (f->wanted >= 0 || (f->at >= f->to && !f->ended))) pthread_cond_wait(&f->changed, &f->lock);
    int n = 0;
    if (f->stop) n = -1;
    else if (f->at < f->to) {
        size_t place = (size_t)(f->at % RING);
        n = f->to - f->at < size ? (int)(f->to - f->at) : size;
        if ((size_t)n > RING - place) n = (int)(RING - place);
        memcpy(to, f->ring + place, n);
        f->at += n;
        pthread_cond_broadcast(&f->changed);
    } else if (f->failed) n = -1;
    pthread_mutex_unlock(&f->lock);
    return n;
}

int64_t net_size(struct net_file *f)
{
    pthread_mutex_lock(&f->lock);
    while (!f->stop && !f->failed && f->size < 0 && f->answered < 1 && !f->ended) pthread_cond_wait(&f->changed, &f->lock);
    int64_t size = f->size;
    pthread_mutex_unlock(&f->lock);
    return size;
}

int64_t net_seek(struct net_file *f, int64_t to)
{
    if (to < 0) return -1;
    pthread_mutex_lock(&f->lock);
    /* a little ahead of the download: waiting for it is quicker than a new connection */
    int near = f->wanted < 0 && !f->failed && to >= f->from && to <= f->to + (f->ended ? 0 : 256 << 10);
    if (near && to <= f->to) f->at = to;
    else if (near) {
        while (!f->stop && !f->failed && !f->ended && f->to < to) { f->at = f->to; pthread_cond_broadcast(&f->changed); pthread_cond_wait(&f->changed, &f->lock); }
        f->at = f->to < to ? f->to : to;
    } else f->wanted = to;
    pthread_cond_broadcast(&f->changed);
    int r = f->stop || (near && f->failed);
    pthread_mutex_unlock(&f->lock);
    return r ? -1 : to;
}

void net_cancel(struct net_file *f)
{
    pthread_mutex_lock(&f->lock);
    __atomic_store_n(&f->stop, 1, __ATOMIC_RELAXED);
    pthread_cond_broadcast(&f->changed);
    pthread_mutex_unlock(&f->lock);
}

void net_close(struct net_file *f)
{
    net_cancel(f);
    pthread_join(f->thread, 0);
    c.cleanup(f->curl);
    pthread_cond_destroy(&f->changed); pthread_mutex_destroy(&f->lock);
    free(f->part); free(f->list); free(f->ring); free(f);
}

/* ---- small answers ---- */
struct answer { char *data; size_t size, room; const volatile int *stop; };

static size_t collect(const char *data, size_t one, size_t count, void *to)
{
    struct answer *a = to;
    size_t n = one * count;
    if (n > (16 << 20) - a->size) return 0;                      /* nothing we ask for is that large */
    if (a->size + n + 1 > a->room) {
        size_t room = (a->size + n) * 2 + 65536;
        char *more = realloc(a->data, room);
        if (!more) return 0;
        a->data = more; a->room = room;
    }
    memcpy(a->data + a->size, data, n);
    a->size += n; a->data[a->size] = 0;
    return n;
}

static int unwanted(void *of, long long a, long long b, long long d, long long e)
{
    const struct answer *f = of;
    (void)a; (void)b; (void)d; (void)e;
    return stopped(f->stop);
}

static char *request(void **session, const char *url, const char *const *headers, const char *post, int *size, long *answered, const volatile int *stop)
{
    struct answer a = {0, 0, 0, stop};
    char error[256] = "";
    void *list = 0;
    long code = 0;
    if (load() < 0 || (!*session && !(*session = c.init()))) return 0;
    void *curl = *session;
    set_up(curl, error);
    if (answered) { c.setopt(curl, FAILONERROR, 0L); c.setopt(curl, FOLLOWLOCATION, 0L); }     /* 7.46 gives our headers to any host it is sent to */
    c.setopt(curl, URL, url);
    c.setopt(curl, WRITEFUNCTION, collect); c.setopt(curl, WRITEDATA, &a);
    c.setopt(curl, XFERINFOFUNCTION, unwanted); c.setopt(curl, XFERINFODATA, &a);
    c.setopt(curl, ACCEPT_ENCODING, "");                        /* packed, whatever it can unpack */
    if (post) { c.setopt(curl, POST, 1L); c.setopt(curl, POSTFIELDS, post); } else c.setopt(curl, HTTPGET, 1L);
    for (; headers && *headers; headers++) { void *l = c.append(list, *headers); if (l) list = l; }
    c.setopt(curl, HTTPHEADER, list);
    int r = c.perform(curl);
    c.getinfo(curl, RESPONSE_CODE, &code);
    c.setopt(curl, HTTPHEADER, (void *)0); c.setopt(curl, ERRORBUFFER, (void *)0);
    c.free_list(list);
    if (answered) *answered = r ? 0 : code;
    if (r || !a.data) {
        if (!stopped(stop)) LOG("net: %s (%d, %ld): %.70s\n", error[0] ? error : "no answer", r, code, url);
        free(a.data);
        return 0;
    }
    double bytes = 0, total = 0, name = 0, secure = 0;
    c.getinfo(curl, SIZE_DOWNLOAD, &bytes); c.getinfo(curl, TOTAL_TIME, &total);
    c.getinfo(curl, NAMELOOKUP_TIME, &name); c.getinfo(curl, APPCONNECT_TIME, &secure);
    if (total > 1) LOG("net: %d ms (name %d, secured %d), %d bytes for %d: %.60s\n", (int)(total * 1000), (int)(name * 1000), (int)(secure * 1000),
                       (int)bytes, (int)a.size, url);
    if (size) *size = (int)a.size;
    return a.data;
}

char *net_fetch(void **session, const char *url, const char *const *headers, const char *post, int *size, const volatile int *stop)
{
    return request(session, url, headers, post, size, 0, stop);
}

char *net_ask(void **session, const char *url, const char *const *headers, const char *post, long *code, const volatile int *stop)
{
    long mine;
    return request(session, url, headers, post, 0, code ? code : &mine, stop);
}

void net_end(void **session) { if (*session) c.cleanup(*session); *session = 0; }
