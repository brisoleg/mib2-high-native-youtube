/* The MIBTube screens, drawn with LVGL. Knows nothing about QNX: tools/preview.c shows the same code on a PC. */
#ifndef MIBTUBE_UI_H
#define MIBTUBE_UI_H
#include <stdint.h>
enum ui_play { PLAY_RUNNING, PLAY_PAUSED, PLAY_WAITING, PLAY_LOADING, PLAY_ENDED, PLAY_FAILED };  /* waiting: for the sound */
enum { UI_PICTURE_W = 364, UI_PICTURE_H = 205, UI_FACE = 44, UI_SCENE_W = 288, UI_SCENE_H = 162, UI_SEARCHING = -1, UI_NO_ANSWER = -2,
       UI_NEXT = 8192 };       /* room for how to go on with a list: 4436 letters for a channel */
struct ui_result { char path[16], title[200], channel[80], about[120], face[200], owner[28]; int seconds; };      /* owner: the number of the channel, or "" */
struct ui_channel { char id[28], name[80], about[120], face[200]; };
struct ui_sound { char code[16], name[64]; int original, on; };          /* one of the languages a video can be heard in */
enum ui_list { UI_WORDS, UI_THIS_WEEK, UI_CHANNEL, UI_FOR_YOU, UI_SUBSCRIPTIONS, UI_WATCHED };       /* the last three belong to the account; it is only read */
enum ui_sign { SIGN_IN = 1, SIGN_STOP, SIGN_OUT };                      /* STOP: the code on the screen is not wanted any more */
enum ui_account_state { ACCOUNT_OUT, ACCOUNT_ASKING, ACCOUNT_CODE, ACCOUNT_IN };
/* Why the account is not (or no longer) signed in. */
enum ui_note { NOTE_NONE, NOTE_NO_NET, NOTE_NO_CODE, NOTE_CODE_OVER, NOTE_CODE_BAD, NOTE_DENIED, NOTE_REVOKED, NOTE_NOT_TOLD };       /* NOT_TOLD: signed out here, Google does not know */
struct ui_account { enum ui_account_state state; enum ui_note note; char code[24], address[80], name[80]; int seconds; };
struct ui_host {
    const char *language;               /* of the unit: "uk_UA", "en_GB"; "" when it is not known */
    void (*speak)(int english);         /* the language YouTube's answers shall be in */
    void (*clock)(char out[8]);         /* "14:05", or "" when the time is not known */
    void (*quit)(void);
    void (*open)(const char *path, int ms);     /* starts to play, from there */
    void (*close)(void);
    void (*pause)(int paused);
    void (*seek)(int ms);
    enum ui_play (*state)(int *ms);
    int (*length)(void);                /* ms, 0: not known yet */
    int (*loaded)(void);                /* ms: loaded up to here, 0: not known */
    void (*search)(const char *words, enum ui_list);    /* on YouTube; returns at once. words: only for the first three; for UI_CHANNEL its number, or the path of one of its videos */
    void (*more)(const char *next, enum ui_list);       /* goes on with a list; next: what next() has said of its last page */
    int (*next)(char *to, int size);    /* of the list just found: how to go on; the length, 0: that was all */
    int (*found)(struct ui_result *to, int most);       /* how many, or UI_SEARCHING, UI_NO_ANSWER */
    void (*channel)(struct ui_channel *to);     /* whose videos the last UI_CHANNEL has found */
    const uint32_t *(*picture)(const char *key);        /* A, R, G, B: of a path for a card, or of a channel's face; NULL: not there (yet) */
    int (*scene)(const char *path, int ms, uint32_t *to);       /* what is to be seen there; 0: not known (yet) */
    int (*quality)(int height);         /* sets it, + 1: also 60 pictures a second; 0: only asks */
    void (*sound)(const char *language);        /* for the next open(): "uk"; "" or not to be had: the original */
    int (*sounds)(struct ui_sound *to, int most);       /* of the video that is open; 0: not known, or only one */
    const char *(*reason)(void);        /* why a video does not play, or "" */
    void (*sign)(enum ui_sign);         /* returns at once */
    void (*account)(struct ui_account *to);
    int (*load)(char *to, int size);    /* what save() was given before; the length, <= 0: nothing */
    void (*save)(const char *text);     /* returns at once */
};
int ui_add_video(const char *path, const char *title, const char *channel, const char *about, const char *face, int seconds);     /* 0 s: not known. Returns its number, < 0: full */
void ui_create(const struct ui_host *host);
void ui_leave(void);                    /* the last save */
/*
 * Where the video is. FULL: under the screens, which are to be laid over it with their transparency; *over is 0 when there
 * is nothing on them. MINI: on the screens. fill: cut at the edges instead of black bars.
 */
enum ui_film { FILM_NONE, FILM_FULL, FILM_MINI };
struct ui_rect { int x, y, w, h; };
enum ui_film ui_film(struct ui_rect *where, int *over, int *fill);
#endif
