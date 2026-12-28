#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "account.h"
#include "json.h"
#include "net.h"
#include "priority.h"
#include "store.h"
#include "youtube.h"

#define LOG(...) do { char l_[200]; int n_ = snprintf(l_, sizeof l_, "mibtube: " __VA_ARGS__); \
                      n_ = write(1, l_, n_ < (int)sizeof l_ ? n_ : (int)sizeof l_ - 1); (void)n_; } while (0)
#ifndef ACCOUNT_SITE                    /* tools/account-test.sh has its own */
#define ACCOUNT_SITE "https://www.youtube.com"
#define ACCOUNT_REVOKE "https://oauth2.googleapis.com/revoke"
#endif
#define TV_AGENT "Mozilla/5.0 (ChromiumStylePlatform) Cobalt/Version"
#define SCOPE "http://gdata.youtube.com https://www.googleapis.com/auth/youtube-paid-content"

/* client .. version: what YouTube's page for televisions calls itself; the key is only good together with them. */
enum { CLIENT, SECRET, VERSION, DEVICE, KEY, NAME, FIELDS, ROOM = 600 };
static struct { char f[FIELDS][ROOM]; } me;                      /* me.f[KEY] is "": nobody */
static char ticket[2100];                                       /* good for an hour: goes with every request */
static time_t ticket_ends;
static char file[256];
static struct ui_account shown;
static time_t code_ends;
static enum ui_sign wanted;
static volatile int stop;                                       /* the sign-in is not wanted any more */
static int threads;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER, ticket_lock = PTHREAD_MUTEX_INITIALIZER;      /* ticket_lock first */
static pthread_cond_t work = PTHREAD_COND_INITIALIZER;

static time_t seconds(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec; }

/* Everything here goes into JSON or a header as it is. */
static int harmless(const char *s) { return *s && !strpbrk(s, "\"\\\r\n\t") && !strchr(s, ' '); }

static void forget(void *secret, size_t size) { volatile char *p = secret; while (size--) *p++ = 0; }

static void tell(enum ui_account_state state, enum ui_note note)
{
    pthread_mutex_lock(&lock);
    shown.state = state;
    shown.note = note;
    snprintf(shown.name, sizeof shown.name, "%.*s", (int)sizeof shown.name - 1, state == ACCOUNT_IN ? me.f[NAME] : "");
    if (state != ACCOUNT_CODE) shown.code[0] = 0;
    pthread_mutex_unlock(&lock);
}

static void keep(void)
{
    char text[sizeof me + 64];
    int n = snprintf(text, sizeof text, "account\t1\n");
    pthread_mutex_lock(&lock);
    for (int i = 0; i < FIELDS; i++) n += snprintf(text + n, sizeof text - n, "%s\n", me.f[i]);
    pthread_mutex_unlock(&lock);
    if (file[0] && store_write(file, text, 0600)) LOG("account: cannot be kept\n");
    forget(text, sizeof text);
}

/* Nobody from now on. */
static void leave(enum ui_note why)
{
    pthread_mutex_lock(&lock);
    forget(&me, sizeof me); forget(ticket, sizeof ticket); ticket_ends = 0;
    pthread_mutex_unlock(&lock);
    if (file[0]) unlink(file);
    tell(ACCOUNT_OUT, why);
}

/* ---- the key ---- */
static char *post(void **session, const char *address, const char *body, long *code, const volatile int *stopped)
{
    const char *const headers[] = {"Content-Type: application/json", "User-Agent: " TV_AGENT, 0};
    return net_ask(session, address, headers, body, code, stopped);
}

/* A ticket from an answer with "access_token". Under ticket_lock. */
static int take_ticket(const char *text)
{
    char t[sizeof ticket];
    int ok = json_string(json_at(text, "access_token"), t, sizeof t) > 0 && harmless(t);
    if (ok) {
        int lasts = (int)json_number(json_at(text, "expires_in"));
        pthread_mutex_lock(&lock);
        strcpy(ticket, t); ticket_ends = seconds() + (lasts > 120 ? lasts - 60 : 60);
        pthread_mutex_unlock(&lock);
    }
    forget(t, sizeof t);
    return ok;
}

/* A new ticket when the old one is over, or was refused. 0: there is one in out. */
static int get_ticket(void **session, const char *refused, char out[sizeof ticket], const volatile int *stopped)
{
    char body[2000], error[60] = "";
    long code = 0;
    int bad = -1;
    pthread_mutex_lock(&ticket_lock);
    if (!me.f[KEY][0]) goto done;
    if (ticket[0] && seconds() < ticket_ends && (!refused || strcmp(refused, ticket))) { strcpy(out, ticket); bad = 0; goto done; }
    snprintf(body, sizeof body, "{\"refresh_token\":\"%s\",\"client_id\":\"%s\",\"client_secret\":\"%s\",\"grant_type\":\"refresh_token\"}",
             me.f[KEY], me.f[CLIENT], me.f[SECRET]);
    char *text = post(session, ACCOUNT_SITE "/o/oauth2/token", body, &code, stopped);
    forget(body, sizeof body);
    if (text && code == 200 && take_ticket(text)) { strcpy(out, ticket); bad = 0; }
    else {
        json_string(json_at(text, "error"), error, sizeof error);
        LOG("account: no ticket: %ld %s\n", code, error);
        if (!strcmp(error, "invalid_grant")) leave(NOTE_REVOKED);
    }
    if (text) forget(text, strlen(text));
    free(text);
done:
    pthread_mutex_unlock(&ticket_lock);
    return bad;
}

char *account_ask(void **session, const char *what, const char *fields, const volatile int *stopped)
{
    char mine[sizeof ticket], header[sizeof ticket + 30], version[60], address[160], *text = 0;
    size_t size = strlen(fields) + 400;
    char *body = malloc(size);
    if (!body) return 0;
    mine[0] = 0;
    for (int turn = 0; turn < 2 && !text; turn++) {
        long code = 0;
        if (get_ticket(session, turn ? mine : 0, mine, stopped)) break;
        pthread_mutex_lock(&lock);
        snprintf(version, sizeof version, "%.40s", me.f[VERSION]);
        pthread_mutex_unlock(&lock);
        snprintf(header, sizeof header, "Authorization: Bearer %s", mine);
        snprintf(address, sizeof address, ACCOUNT_SITE "/youtubei/v1/%s?prettyPrint=false", what);
        snprintf(body, size, "{\"context\":{\"client\":{\"clientName\":\"TVHTML5\",\"clientVersion\":\"%s\",%s,"
                 "\"tvAppInfo\":{\"appQuality\":\"TV_APP_QUALITY_FULL_ANIMATION\"},\"webpSupport\":false}}%s}", version, yt_place(), fields);
        const char *const headers[] = {"Content-Type: application/json", "Origin: https://www.youtube.com", "User-Agent: " TV_AGENT,
                                       "X-YouTube-Client-Name: 7", header, 0};
        text = net_ask(session, address, headers, body, &code, stopped);
        if (text && code != 200) { LOG("account: %s: answer %ld\n", what, code); free(text); text = 0; }
        if (code != 401) break;                                 /* 401: the ticket is over before its time */
    }
    forget(mine, sizeof mine); forget(header, sizeof header);
    free(body);
    return text;
}

/* ---- signing in ---- */
/* What is between two marks, from *at on. */
static int between(const char **at, const char *before, const char *after, char *out, int size)
{
    const char *p = strstr(*at, before), *e = p ? strstr(p + strlen(before), after) : 0;
    if (!e) return 0;
    p += strlen(before);
    if (e - p < 1 || e - p >= size) return 0;
    memcpy(out, p, e - p); out[e - p] = 0;
    *at = e + strlen(after);
    return 1;
}

/* YouTube's page for televisions names its script, and the script the client's id and secret (as SmartTube reads them). */
static int read_client(void **session, char f[FIELDS][ROOM])
{
    static const char mark[] = ".apps.googleusercontent.com";
    char script[1000], address[1100];
    const char *const headers[] = {"User-Agent: " TV_AGENT, 0};
    char *page = net_fetch(session, ACCOUNT_SITE "/tv", headers, 0, 0, &stop);
    const char *p = page, *q = page;
    int ok = p && between(&p, "id=\"base-js\" src=\"", "\"", script, sizeof script);
    if (page && !between(&q, "\"INNERTUBE_CLIENT_VERSION\":\"", "\"", f[VERSION], 40)) ok = 0;
    free(page);
    if (!ok || script[0] != '/' || script[1] == '/' || !harmless(f[VERSION])) return 0;         /* only YouTube's own host */
    snprintf(address, sizeof address, ACCOUNT_SITE "%s", script);
    char *code = net_fetch(session, address, headers, 0, 0, &stop);
    ok = 0;
    for (p = code; p && !ok && (p = strstr(p, "clientId:\"")); ) {
        const char *here = p;
        p += 10;
        if (!between(&here, "clientId:\"", "\"", f[CLIENT], 200) || !strstr(f[CLIENT], mark)) continue;
        /* ,name:"secret" */
        size_t name = strcspn(here, "\"");
        if (*here != ',' || name > 12 || here[name - 1] != ':') continue;
        ok = between(&here, ":\"", "\"", f[SECRET], 100) && harmless(f[CLIENT]) && harmless(f[SECRET]);
    }
    free(code);
    return ok;
}

static void random_name(char out[33])
{
    unsigned char r[16] = {0};
    struct timespec t;
    int fd = open("/dev/urandom", O_RDONLY), n = fd < 0 ? 0 : (int)read(fd, r, sizeof r);
    if (fd >= 0) close(fd);
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (n < 16) for (int i = 0; i < 16; i++) r[i] ^= (unsigned char)(t.tv_nsec >> i % 4 * 7 ^ i * 37);
    for (int i = 0; i < 16; i++) snprintf(out + i * 2, 3, "%02x", r[i]);
}

static void read_name(void **session)
{
    char name[80] = "";
    char *text = account_ask(session, "account/accounts_list", ",\"accountReadMask\":{\"returnOwner\":true,\"returnBrandAccounts\":true,\"returnPersonaAccounts\":false}", &stop);
    const char *p = text ? strstr(text, "\"accountItem\":{") : 0;
    if (p) json_label(json_at(p + 14, "accountName"), name, sizeof name);
    free(text);
    for (char *c = name; *c; c++) if ((unsigned char)*c < ' ') *c = ' ';
    pthread_mutex_lock(&lock);
    strcpy(me.f[NAME], name);
    pthread_mutex_unlock(&lock);
}

static void sign_in(void **session)
{
    static char f[FIELDS][ROOM];
    char body[2000], device[300], error[60], address[80];
    long code = 0;
    memset(f, 0, sizeof f);
    tell(ACCOUNT_ASKING, NOTE_NONE);
    if (!read_client(session, f)) { LOG("account: the page for televisions was not understood, or did not come\n"); tell(ACCOUNT_OUT, NOTE_NO_NET); return; }
    random_name(f[DEVICE]);
    snprintf(body, sizeof body, "{\"client_id\":\"%s\",\"device_id\":\"%s\",\"model_name\":\"ytlr::\",\"scope\":\"" SCOPE "\"}", f[CLIENT], f[DEVICE]);
    char *text = post(session, ACCOUNT_SITE "/o/oauth2/device/code", body, &code, &stop), shown_code[24];
    int ok = json_string(json_at(text, "device_code"), device, sizeof device) > 0 && harmless(device) &&
             json_string(json_at(text, "user_code"), shown_code, sizeof shown_code) > 0 &&
             json_string(json_at(text, "verification_url"), address, sizeof address) > 0 && !strncmp(address, "https://", 8);
    int lasts = (int)json_number(json_at(text, "expires_in")), pause = (int)json_number(json_at(text, "interval"));
    free(text);
    if (!ok) { LOG("account: no code: %ld\n", code); tell(ACCOUNT_OUT, code ? NOTE_NO_CODE : NOTE_NO_NET); return; }
    if (pause < 3 || pause > 60) pause = 5;
    pthread_mutex_lock(&lock);
    strcpy(shown.code, shown_code); strcpy(shown.address, address);
    code_ends = seconds() + (lasts > 0 ? lasts : 600);
    pthread_mutex_unlock(&lock);
    tell(ACCOUNT_CODE, NOTE_NONE);
    LOG("account: a code is shown\n");
    snprintf(body, sizeof body, "{\"code\":\"%s\",\"client_id\":\"%s\",\"client_secret\":\"%s\",\"grant_type\":\"http://oauth.net/grant_type/device/1.0\"}",
             device, f[CLIENT], f[SECRET]);
    enum ui_note why = NOTE_NONE;
    int over = 0;
    for (ok = 0; !ok && !over; ) {
        for (int i = 0; i < pause * 10 && !stop; i++) usleep(100000);
        if (stop) break;
        if (seconds() >= code_ends) { why = NOTE_CODE_OVER; break; }
        text = post(session, ACCOUNT_SITE "/o/oauth2/token", body, &code, &stop);
        error[0] = 0;
        json_string(json_at(text, "error"), error, sizeof error);
        pthread_mutex_lock(&ticket_lock);
        if (!stop && json_string(json_at(text, "refresh_token"), f[KEY], sizeof f[KEY]) > 0 && harmless(f[KEY]) && take_ticket(text)) {
            pthread_mutex_lock(&lock); memcpy(&me, f, sizeof me); pthread_mutex_unlock(&lock);
            ok = 1;
        }
        pthread_mutex_unlock(&ticket_lock);
        if (text) forget(text, strlen(text));
        free(text);
        if (ok || !error[0] || !strcmp(error, "authorization_pending")) continue;       /* no answer at all: the Wi-Fi may come back */
        if (!strcmp(error, "slow_down")) pause += 5;
        else { LOG("account: %s\n", error); over = 1; why = !strcmp(error, "access_denied") ? NOTE_DENIED : NOTE_CODE_BAD; }
    }
    forget(body, sizeof body); forget(device, sizeof device); forget(f, sizeof f);
    if (!ok) { tell(ACCOUNT_OUT, why); return; }
    read_name(session);
    keep();
    LOG("account: signed in\n");
    tell(ACCOUNT_IN, NOTE_NONE);
}

/* Google is told, so that the key is dead also for someone who has copied it. */
static void sign_out(void **session)
{
    char body[ROOM * 3 + 10];
    long code = 0;
    pthread_mutex_lock(&ticket_lock);
    int n = snprintf(body, sizeof body, "token=");
    for (const char *p = me.f[KEY]; *p && n < (int)sizeof body - 4; p++) n += snprintf(body + n, sizeof body - n, "%%%02X", (unsigned char)*p);
    int was = me.f[KEY][0] != 0;
    leave(NOTE_NONE);
    pthread_mutex_unlock(&ticket_lock);
    if (was) {
        const char *const headers[] = {"Content-Type: application/x-www-form-urlencoded", 0};
        free(net_ask(session, ACCOUNT_REVOKE, headers, body, &code, 0));
        LOG("account: signed out, Google: %ld\n", code);
        if (code != 200) tell(ACCOUNT_OUT, NOTE_NOT_TOLD);
    }
    forget(body, sizeof body);
}

static void *worker(void *arg)
{
    (void)arg;
    run_at(IN_BACKGROUND);
    for (;;) {
        void *session = 0;
        pthread_mutex_lock(&lock);
        while (!wanted) pthread_cond_wait(&work, &lock);
        enum ui_sign what = wanted;
        wanted = 0; stop = 0;
        pthread_mutex_unlock(&lock);
        if (what == SIGN_IN && !me.f[KEY][0]) sign_in(&session);
        if (what == SIGN_OUT) sign_out(&session);
        net_end(&session);
    }
    return 0;
}

void account_do(enum ui_sign what)
{
    pthread_mutex_lock(&lock);
    if (what != SIGN_IN) stop = 1;                              /* ends a sign-in that waits */
    if (what == SIGN_IN && threads && !me.f[KEY][0]) shown.state = ACCOUNT_ASKING;
    if (what != SIGN_STOP) { wanted = what; pthread_cond_signal(&work); }
    else { if (wanted == SIGN_IN) shown.state = ACCOUNT_OUT; wanted = 0; }
    pthread_mutex_unlock(&lock);
}

void account_look(struct ui_account *to)
{
    pthread_mutex_lock(&lock);
    *to = shown;
    int left = (int)(code_ends - seconds());
    to->seconds = shown.state == ACCOUNT_CODE && left > 0 ? left : 0;
    pthread_mutex_unlock(&lock);
}

void account_init(const char *folder)
{
    pthread_t t;
    pthread_attr_t a;
    if (folder && strlen(folder) <= 200) {
        char text[sizeof me + 64], *p = text, *end;
        snprintf(file, sizeof file, "%s/account.txt", folder);
        int fd = open(file, O_RDONLY), n = fd < 0 ? 0 : (int)read(fd, text, sizeof text - 1), i = -1;
        if (fd >= 0) close(fd);
        text[n > 0 ? n : 0] = 0;
        for (; i < FIELDS && (end = strchr(p, '\n')); i++, p = end + 1) {
            *end = 0;
            if (i < 0 ? strcmp(p, "account\t1") != 0 : (int)strlen(p) >= (int)sizeof me.f[0] || (i != NAME && !harmless(p))) break;
            if (i >= 0) strcpy(me.f[i], p);
        }
        if (i < FIELDS) forget(&me, sizeof me);
        else tell(ACCOUNT_IN, NOTE_NONE);
        forget(text, sizeof text);
    }
    pthread_attr_init(&a); pthread_attr_setstacksize(&a, 256 * 1024);
    threads = !pthread_create(&t, &a, worker, 0);
    pthread_attr_destroy(&a);
}
