#include "qnx.h"
#include "media.h"
#include "play.h"

static int in = -1, out = -1, heard, wanted, asked, answered;
static u32 asked_at, reopened_at;
static char playing[600];                       /* what is on, to open it again */
static int was_ready;

static u32 now_ms(void) { struct qnx_time t; clock_gettime(2, &t); return t.sec * 1000 + t.nsec / 1000000; }

static void tell(char c) { if (out >= 0 && write(out, &c, 1) != 1) LOG("sound: the HMI does not listen\n"); }

static void ask(void)
{
    if (heard) return;
    tell('+'); asked = 1; answered = 0; asked_at = now_ms();
}

void play_init(int answers, int requests)
{
    in = answers; out = requests;
    heard = in < 0;
    if (in >= 0) fcntl(in, 4, 0200);                    /* F_SETFL, O_NONBLOCK */
}

void play_poll(void)
{
    char c;
    while (in >= 0 && read(in, &c, 1) == 1) {
        answered = 1;
        if (c != 'A' && c != 'P' && c != 'L') continue; /* W: the request is on its way */
        LOG("sound: %s\n", c == 'A' ? "we are heard" : c == 'P' ? "not now" : "another source has it");
        heard = c == 'A';
        if (c == 'L') wanted = asked = 0;               /* the user has chosen the radio: no jumping back */
        media_pause(!heard || !wanted);
    }
    enum media_state now = media_state();
    if (now == MEDIA_READY) was_ready = 1;
    /* YouTube sometimes ends a connection for good, and its addresses get old: fresh ones, at the same place */
    if (now == MEDIA_FAILED && was_ready && wanted && !strncmp(playing, "yt:", 3) && now_ms() - reopened_at > 20000) {
        int ms = media_position();
        LOG("open again at %d ms\n", ms);
        reopened_at = now_ms(); was_ready = 0;
        media_open(playing, ms);
        if (heard) media_pause(0);
    }
    if (asked && in >= 0 && media_state() == MEDIA_FAILED) {    /* found out only now: nothing will play */
        tell('-');
        asked = heard = wanted = 0;
    }
    /* right after the start of the unit the HMI's sound service is not there yet */
    if (asked && !answered && wanted && now_ms() - asked_at > 1000) ask();
}

void play_open(const char *path, int ms)
{
    snprintf(playing, sizeof playing, "%s", path);
    was_ready = 0; reopened_at = now_ms() - 20001;
    media_open(path, ms);
    wanted = media_state() != MEDIA_FAILED;
    if (!wanted) return;
    ask();
    if (heard) media_pause(0);
}

/* Between two videos the sound stays ours; play_close gives it back. */
void play_close(void)
{
    media_close();
    wanted = 0;
    if (asked) tell('-');
    asked = 0; heard = in < 0;
}

void play_pause(int paused)
{
    if (media_state() == MEDIA_ENDED && !paused) media_seek(0);
    wanted = !paused;
    if (wanted) ask();
    media_pause(!wanted || !heard);
}

void play_seek(int ms) { media_seek(ms); }

enum ui_play play_state(int *ms)
{
    enum media_state s = media_state();
    *ms = media_position();
    if (s == MEDIA_FAILED || s == MEDIA_NONE) return PLAY_FAILED;
    if (s == MEDIA_ENDED) return PLAY_ENDED;
    return !wanted ? PLAY_PAUSED : !heard ? PLAY_WAITING : media_loading() ? PLAY_LOADING : PLAY_RUNNING;
}
