/* What the parts of the screens share: ui.c (pages), ui_player.c (player), ui_data.c (videos and what is kept). */
#ifndef MIBTUBE_UI_KIT_H
#define MIBTUBE_UI_KIT_H
#include <lvgl.h>
#include <string.h>
#include "ui.h"

/* Material Icons; tools/icons.py keeps only the ones written here */
#define IC_HOME "\ue88a"
#define IC_SEARCH "\ue8b6"
#define IC_STAR "\ue838"
#define IC_STAR_OFF "\ue83a"
#define IC_HISTORY "\ue889"
#define IC_SETTINGS "\ue8b8"
#define IC_PLAY "\ue037"
#define IC_PAUSE "\ue034"
#define IC_REPLAY "\ue042"
#define IC_PREV "\ue045"
#define IC_NEXT "\ue044"
#define IC_BACK_10 "\ue059"
#define IC_ON_10 "\ue056"
#define IC_DOWN "\ue313"
#define IC_CLOSE "\ue5cd"
#define IC_ERASE "\ue14a"
#define IC_LIST "\ue05f"
#define IC_CARD "\ue623"
#define IC_INFO "\ue88f"
#define IC_QUALITY "\ue429"
#define IC_ERROR "\ue001"
#define IC_DELETE "\ue872"
#define IC_FIT "\ue85b"
#define IC_SPEED "\ue425"
#define IC_VOICE "\ue8e2"
#define IC_PERSON "\ue7fd"
#define IC_GLOBE "\ue894"
#define IC_LEFT "\ue5c4"

enum { W = 1280, H = 640, RAIL = 116, TOP = 72, GAP = 18, MINI = 92, CARDS = 240, AROUND = 72, PAGE_W = W - RAIL };
enum { C_BG = 0x0f0f0f, C_PANEL = 0x1c1c1c, C_FIELD = 0x272727, C_PRESS = 0x3a3a3a, C_TEXT = 0xf1f1f1, C_DIM = 0xaaaaaa,
       C_FAINT = 0x5c5c5c, C_BLUE = 0x3ea6ff, C_RED = 0xff0033 };

/* ---- ui_data.c ---- */
struct video {
    const char *path, *title, *channel, *about, *face;
    char owner[28];                     /* the number of the channel, "": not known */
    char *newer;                        /* memory of a later about, 0: it is still the first */
    int seconds, at;                    /* at: s, how far it was watched */
    uint32_t shade;
    uint8_t star, gone;                 /* gone: remembered, but its card is not in the unit */
};
struct settings { int autoplay, resume, fill, counter, language, screens; };   /* screens: their language. 0: as the unit, 1: Ukrainian, 2: English */
extern int english;                     /* what the screens speak now */
#define TR(ukrainian, in_english) (english ? (in_english) : (ukrainian))
extern const char *const languages[3]; /* of the sound, for set.language; the first: the original */
enum { FILES = 6000, SEEN = 100, RECENT = 8 };
extern struct video video[FILES];
extern int videos, seen_count, recent_count;
extern short seen[SEEN + 1];            /* history, newest first */
extern char recent[RECENT][256];        /* searches, newest first */
extern struct settings set;
extern const struct ui_host *host;
void data_load(void);
void data_changed(void);                /* saved soon */
void data_tick(void);
void data_save(void);
void data_seen(int v);
void data_searched(const char *words);
int data_stars(void);
int on_youtube(int v);

/* ---- ui.c ---- */
extern lv_font_t *f_small, *f_text, *f_title, *f_big, *i_small, *i_text, *i_big, *i_huge;
extern lv_obj_t *pages;                 /* everything but the player */
lv_color_t rgb(uint32_t c);
lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius);
lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color);
lv_obj_t *line(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color, int x, int y, int w, int lines);
void on_click(lv_obj_t *o, lv_event_cb_t cb, intptr_t arg);
lv_obj_t *icon_button(lv_obj_t *parent, const char *icon, const lv_font_t *font, int x, int y, int w, int h, lv_event_cb_t cb, intptr_t arg);
lv_obj_t *pill(lv_obj_t *parent, const char *text, int on, lv_event_cb_t cb, intptr_t arg);
lv_obj_t *switch_on(lv_obj_t *parent, int x, int y, int *value, lv_event_cb_t also);
void set_text(lv_obj_t *l, const char *text);
void clock_text(char *out, int s);
void picture_of(lv_image_dsc_t *d, const uint32_t *pixels, int w, int h);
void page_resize(void);                 /* the small player has come or gone */
void channel_open(int v);               /* the page of the channel this video is from */
void page_again(void);                  /* what it shows may have changed */
extern const int qualities[4];
const char *quality_name(int q);

/* ---- ui_player.c ---- */
void player_create(void);
void player_open(int v, const int *list, int count);    /* list: what comes before and after it */
void player_tick(lv_timer_t *t);
void player_language(void);             /* the screens speak another language now */
int player_is_mini(void), player_is_full(void);
#endif
