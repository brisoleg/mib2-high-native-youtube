/*
 * The MIBTube pages on LVGL: sections at the left, a line with chips, a title or the search field at the top, cards.
 * Videos: the files the unit has found (ui_add_video) and what YouTube finds. A video keeps its number in video[].
 */
#include "ui_kit.h"

enum { CARD_W = UI_PICTURE_W, CARD_H = UI_PICTURE_H + 122, KEYS_H = 300, FOUND = 48, MOST = 200, NEAR = 900, AGAIN_MS = 15000, OLD_MS = 30 * 60000, FRESH_MS = 60000 };
enum { S_HOME, S_SEARCH, S_STARS, S_HISTORY, S_OPTIONS, SECTIONS, S_CHANNEL = SECTIONS };      /* a channel has no button at the left: it is opened from a video */

/* The chips of the first page: what each one looks for. The unit's own files are found by the search. */
static const struct { const char *name[2], *words[2]; enum ui_list from; } topic[] = {      /* Ukrainian, English */
    {{"Для вас", "For you"}, {"", ""}, UI_FOR_YOU}, {{"Підписки", "Subscriptions"}, {"", ""}, UI_SUBSCRIPTIONS},
    {{"Популярне", "Popular"}, {"популярне в Україні", "popular this week"}, UI_THIS_WEEK},
    {{"Музика", "Music"}, {"українська музика новинки", "new music videos"}, UI_WORDS},
    {{"Новини", "News"}, {"новини України сьогодні", "world news today"}, UI_THIS_WEEK},
    {{"Авто", "Cars"}, {"авто огляд тест-драйв", "car review test drive"}, UI_THIS_WEEK},
    {{"Ігри", "Games"}, {"ігри українською", "gaming"}, UI_THIS_WEEK},
    {{"Гумор", "Comedy"}, {"гумор українською", "stand up comedy"}, UI_THIS_WEEK},
    {{"Подкасти", "Podcasts"}, {"подкаст українською", "podcast full episode"}, UI_WORDS}};
enum { TOPICS = sizeof topic / sizeof *topic, POPULAR = 2 };      /* the ones before POPULAR belong to the account */

/* The cards of the page that is on. Pictures come later, one by one. */
static struct card { int v; lv_obj_t *all, *thumb, *face, *image, *face_image; lv_image_dsc_t picture, face_picture; } card[CARDS];
static int cards;
/* What YouTube has found. Only one search at a time runs. */
static struct found { int state, count, v[MOST], more, empty; uint32_t at, pause; char *next; enum ui_list from; } feed[TOPICS], hits, watched, of_channel;       /* watched: the history of the account */
static int only_here;                                           /* the history: of the car, not of the account */
static struct found *asking;                                    /* its state is UI_SEARCHING, or more is on: the next page is awaited */
static lv_obj_t *soon[6];                                        /* the shapes below the last card while more is awaited */
static int soons;
static struct ui_account account;
static struct ui_channel channel;                               /* the one whose page is on, */
static int channel_video, back_to, back_y;                      /* the video it was opened from, and where from */
static lv_obj_t *channel_face;
static lv_image_dsc_t channel_picture;
static lv_obj_t *code_time;
static int section, chosen = POPULAR, keys_mode, keys_on, sure;           /* sure: the button that waits for a second touch */
static char query[256], asked[256];                             /* asked: what YouTube was asked for */

extern const unsigned char font_text[], font_text_end[], font_icons[], font_icons_end[];
lv_font_t *f_small, *f_text, *f_title, *f_big, *i_small, *i_text, *i_big, *i_huge;
const struct ui_host *host;
lv_obj_t *pages;
static lv_obj_t *head, *page, *grid, *side[SECTIONS], *clock_label, *field, *keys;
static void show_section(int s);
static void screens_clicked(lv_event_t *e);

/* ---- small helpers ---- */
lv_color_t rgb(uint32_t c) { return lv_color_hex(c); }

lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color, int radius)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_set_style_bg_color(o, rgb(color), 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(o, radius, 0);
    lv_obj_set_scrollable(o, false);
    return o;
}

lv_obj_t *label(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, text);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, rgb(color), 0);
    return l;
}

/* So many lines; it ends with dots when they are not enough. */
lv_obj_t *line(lv_obj_t *parent, const char *text, const lv_font_t *font, uint32_t color, int x, int y, int w, int lines)
{
    lv_obj_t *l = label(parent, text, font, color);
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(l, x, y);
    lv_obj_set_size(l, w, lv_font_get_line_height(font) * lines);
    return l;
}

void on_click(lv_obj_t *o, lv_event_cb_t cb, intptr_t arg)
{
    lv_obj_set_clickable(o, true);
    lv_obj_add_event_cb(o, cb, LV_EVENT_CLICKED, (void *)arg);
}

lv_obj_t *icon_button(lv_obj_t *parent, const char *icon, const lv_font_t *font, int x, int y, int w, int h, lv_event_cb_t cb, intptr_t arg)
{
    lv_obj_t *b = box(parent, x, y, w, h, C_PRESS, 16);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, LV_STATE_PRESSED);
    lv_obj_center(label(b, icon, font, C_TEXT));
    on_click(b, cb, arg);
    return b;
}

lv_obj_t *pill(lv_obj_t *parent, const char *text, int on, lv_event_cb_t cb, intptr_t arg)
{
    lv_obj_t *b = box(parent, 0, 0, LV_SIZE_CONTENT, 50, on ? C_TEXT : C_FIELD, 12);
    lv_obj_set_style_pad_hor(b, 22, 0);
    lv_obj_set_style_bg_color(b, rgb(on ? 0xcccccc : C_PRESS), LV_STATE_PRESSED);
    lv_obj_center(label(b, text, f_text, on ? C_BG : C_TEXT));
    on_click(b, cb, arg);
    return b;
}

static void switched(lv_event_t *e)
{
    int *value = lv_event_get_user_data(e);
    *value = lv_obj_has_state(lv_event_get_target_obj(e), LV_STATE_CHECKED);
    data_changed();
}

lv_obj_t *switch_on(lv_obj_t *parent, int x, int y, int *value, lv_event_cb_t also)
{
    lv_obj_t *sw = lv_switch_create(parent);
    lv_obj_remove_style_all(sw);
    lv_obj_set_pos(sw, x, y); lv_obj_set_size(sw, 84, 44);
    lv_obj_set_ext_click_area(sw, 20);
    lv_obj_set_style_radius(sw, 22, 0); lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, 0); lv_obj_set_style_bg_color(sw, rgb(C_FAINT), 0);
    lv_obj_set_style_radius(sw, 22, LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, rgb(C_BLUE), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_radius(sw, 22, LV_PART_KNOB); lv_obj_set_style_bg_opa(sw, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_bg_color(sw, rgb(0xffffff), LV_PART_KNOB); lv_obj_set_style_pad_all(sw, -5, LV_PART_KNOB);
    if (*value) lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, switched, LV_EVENT_VALUE_CHANGED, value);
    if (also) lv_obj_add_event_cb(sw, also, LV_EVENT_VALUE_CHANGED, NULL);
    return sw;
}

void set_text(lv_obj_t *l, const char *text) { if (strcmp(text, lv_label_get_text(l))) lv_label_set_text(l, text); }

void clock_text(char *out, int s)
{
    if (s >= 3600) lv_snprintf(out, 12, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else lv_snprintf(out, 12, "%d:%02d", s / 60, s % 60);
}

void picture_of(lv_image_dsc_t *d, const uint32_t *pixels, int w, int h)
{
    *d = (lv_image_dsc_t){.header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_ARGB8888, .w = w, .h = h, .stride = w * 4},
                          .data_size = w * h * 4, .data = (const uint8_t *)pixels};
    lv_image_cache_drop(d);
}

const int qualities[4] = {360, 480, 720, 721};
const char *quality_name(int q) { return q == 360 ? "360p" : q == 480 ? "480p" : q == 720 ? "720p" : "720p60"; }

const char *const languages[3] = {"", "uk", "en"};
int english;

static uint32_t lower(uint32_t c)
{
    if ((c >= 'A' && c <= 'Z') || (c >= 0x410 && c <= 0x42f)) return c + 32;
    if (c >= 0x400 && c <= 0x40f) return c + 80;
    return c == 0x490 ? 0x491 : c;
}

static uint32_t next_char(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    uint32_t c = *p++;
    int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
    if (more) c &= 0x3f >> more;
    while (more-- && *p) c = c << 6 | (*p++ & 0x3f);
    *s = (const char *)p;
    return lower(c);
}

static int contains(const char *text, const char *what)
{
    for (;;) {
        const char *t = text, *w = what;
        for (;;) {
            if (!*w) return 1;
            if (!*t) return 0;
            if (next_char(&t) != next_char(&w)) break;
        }
        next_char(&text);
    }
}

static int page_height(void) { return H - TOP - (player_is_mini() ? MINI : 0); }

void page_resize(void)
{
    if (!page) return;
    lv_obj_set_height(page, page_height());
    if (grid) lv_obj_set_height(grid, page_height() - (keys_on ? KEYS_H : 0));
    if (keys) lv_obj_set_y(keys, page_height() - KEYS_H);
}

/* ---- cards ---- */
static void card_clicked(lv_event_t *e)
{
    int list[CARDS];
    for (int i = 0; i < cards; i++) list[i] = card[i].v;
    player_open((int)(intptr_t)lv_event_get_user_data(e), list, cards);
}

static void channel_clicked(lv_event_t *e) { channel_open((int)(intptr_t)lv_event_get_user_data(e)); }

static uint32_t first_letter(const char *s)
{
    uint32_t c = *s ? next_char(&s) : '?';                      /* a small one: make it large again */
    if ((c >= 'a' && c <= 'z') || (c >= 0x430 && c <= 0x44f)) return c - 32;
    if (c >= 0x450 && c <= 0x45f) return c - 80;
    return c;
}

static void round_letter(lv_obj_t *face, const char *name)      /* until its picture comes */
{
    char letter[5] = "";
    uint32_t u = first_letter(name);
    if (u < 0x80) letter[0] = (char)u; else if (u < 0x800) { letter[0] = (char)(0xc0 | u >> 6); letter[1] = (char)(0x80 | (u & 63)); }
    lv_obj_center(label(face, letter, f_text, 0xffffff));
}

static void channel_area(lv_obj_t *card, int x, int y, int w, int h, int v)
{
    lv_obj_t *a = box(card, x, y, w, h, C_PRESS, 10);
    lv_obj_set_style_bg_opa(a, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(a, LV_OPA_COVER, LV_STATE_PRESSED);
    on_click(a, channel_clicked, v);
}

static void add_card(int v)
{
    if (cards >= CARDS || video[v].gone) return;
    const struct video *f = video + v;
    lv_obj_t *all = box(grid, 0, 0, CARD_W, CARD_H, C_FIELD, 14);
    lv_obj_set_style_bg_opa(all, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(all, LV_OPA_COVER, LV_STATE_PRESSED);
    on_click(all, card_clicked, v);
    struct card *c = card + cards++;
    c->v = v; c->all = all; c->image = c->face_image = NULL;
    c->thumb = box(all, 0, 0, CARD_W, UI_PICTURE_H, on_youtube(v) ? C_FIELD : f->shade, 14);
    lv_obj_set_clickable(c->thumb, false);
    if (!on_youtube(v)) { lv_obj_t *play = label(c->thumb, IC_PLAY, i_big, 0xffffff); lv_obj_set_style_text_opa(play, LV_OPA_80, 0); lv_obj_center(play); }
    if (f->seconds > 0) {
        char length[12];
        clock_text(length, f->seconds);
        lv_obj_t *badge = label(c->thumb, length, f_small, C_TEXT);
        lv_obj_set_style_bg_color(badge, rgb(0), 0); lv_obj_set_style_bg_opa(badge, LV_OPA_80, 0);
        lv_obj_set_style_radius(badge, 6, 0);
        lv_obj_set_style_pad_hor(badge, 7, 0); lv_obj_set_style_pad_ver(badge, 1, 0);
        lv_obj_align(badge, LV_ALIGN_BOTTOM_RIGHT, -8, f->at ? -14 : -8);
    }
    if (f->at > 0 && f->seconds > 0) {                          /* how far it was watched */
        int w = CARD_W - 16, done = f->at >= f->seconds ? w : (int)((int64_t)f->at * w / f->seconds);
        lv_obj_set_clickable(box(c->thumb, 8, UI_PICTURE_H - 6, w, 4, C_FAINT, 2), false);
        lv_obj_set_clickable(box(c->thumb, 8, UI_PICTURE_H - 6, done < 4 ? 4 : done, 4, C_RED, 2), false);
    }
    int x = UI_FACE + 14, y = UI_PICTURE_H + 9, h = lv_font_get_line_height(f_text), small = lv_font_get_line_height(f_small);
    lv_point_t need;
    lv_text_get_size(&need, f->title, f_text, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    int lines = need.x > CARD_W - x - 4 ? 2 : 1;
    if (on_youtube(v) && section != S_CHANNEL) {                /* the face and the name lead to the channel, all the rest to the video */
        channel_area(all, 0, UI_PICTURE_H + 4, x - 4, CARD_H - UI_PICTURE_H - 4, v);
        channel_area(all, x - 6, y + h * lines - 2, CARD_W - x + 6, CARD_H - y - h * lines + 2, v);        /* down to the edge: a finger needs room */
    }
    c->face = box(all, 2, UI_PICTURE_H + 12, UI_FACE, UI_FACE, f->shade, UI_FACE / 2);
    lv_obj_set_clickable(c->face, false);
    if (on_youtube(v) || !strncmp(f->path, "http", 4)) round_letter(c->face, *f->channel ? f->channel : f->title);
    else lv_obj_center(label(c->face, IC_CARD, i_small, 0xffffff));
    lv_obj_t *title = line(all, f->title, f_text, C_TEXT, x, y, CARD_W - x - 4, 2);
    lv_obj_set_height(title, h * lines);
    line(all, f->channel, f_small, C_DIM, x, y + h * lines + 1, CARD_W - x - 4, 1);
    line(all, f->about, f_small, C_DIM, x, y + h * lines + small + 1, CARD_W - x - 4, 1);
}

static lv_obj_t *put_picture(lv_obj_t *in, lv_image_dsc_t *d, const uint32_t *pixels, int w, int h)
{
    picture_of(d, pixels, w, h);
    lv_obj_set_style_bg_opa(in, LV_OPA_TRANSP, 0);
    lv_obj_t *image = lv_image_create(in);
    lv_image_set_src(image, d);
    lv_obj_move_to_index(image, 0);
    return image;
}

static void drop_picture(lv_obj_t *in, lv_obj_t **image, lv_image_dsc_t *d)
{
    if (*image) lv_obj_delete(*image);
    *image = NULL; d->data = NULL;
    lv_obj_set_style_bg_opa(in, LV_OPA_COVER, 0);
}

/* Puts the pictures that have arrived on their cards. Asking for one keeps it in memory, so a card near the screen asks
 * every time; one that is far away gives its picture back, because its place in memory may go to another one. */
static const uint32_t *face_of(int v)                           /* the address is known, or the channel, or only the video */
{
    char key[32];
    if (*video[v].face) return host->picture(video[v].face);
    if (*video[v].owner) return host->picture(video[v].owner);
    if (!on_youtube(v)) return NULL;
    lv_snprintf(key, sizeof key, "by:%s", video[v].path);
    return host->picture(key);
}

static void look_for_pictures(void)
{
    const uint32_t *face = channel_face ? *channel.face ? host->picture(channel.face) : face_of(channel_video) : NULL;
    if (face && channel_picture.data != (const uint8_t *)face) {
        lv_obj_clean(channel_face);
        put_picture(channel_face, &channel_picture, face, UI_FACE, UI_FACE);
    }
    if (!cards) return;
    lv_obj_update_layout(grid);
    int top = lv_obj_get_scroll_y(grid);
    for (int i = 0; i < cards; i++) {
        struct card *c = card + i;
        int y = lv_obj_get_y(c->all);
        if (y + CARD_H < top - NEAR || y > top + H + NEAR) { drop_picture(c->thumb, &c->image, &c->picture); if (c->face_image) drop_picture(c->face, &c->face_image, &c->face_picture); continue; }
        const uint32_t *pixels = host->picture(video[c->v].path);
        if (pixels && c->picture.data != (const uint8_t *)pixels) c->image = put_picture(c->thumb, &c->picture, pixels, UI_PICTURE_W, UI_PICTURE_H);
        pixels = face_of(c->v);
        if (pixels && c->face_picture.data != (const uint8_t *)pixels) {
            lv_obj_clean(c->face);                              /* the letter */
            c->face_image = put_picture(c->face, &c->face_picture, pixels, UI_FACE, UI_FACE);
        }
    }
}

static lv_obj_t *scroll_area(void)
{
    lv_obj_t *a = box(page, 0, 0, PAGE_W, page_height() - (keys_on ? KEYS_H : 0), C_BG, 0);
    lv_obj_set_scrollable(a, true);
    lv_obj_set_scroll_dir(a, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(a, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_width(a, 5, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(a, rgb(C_DIM), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(a, LV_OPA_60, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(a, 3, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_hor(a, GAP, 0);
    lv_obj_set_style_pad_top(a, 6, 0);
    lv_obj_set_style_pad_bottom(a, GAP, 0);
    lv_obj_set_style_pad_gap(a, GAP, 0);
    lv_obj_set_flex_flow(a, LV_FLEX_FLOW_ROW_WRAP);
    return a;
}

static void drop_cards(void)
{
    if (grid) lv_obj_clean(grid);
    soons = 0;
    for (int i = 0; i < cards; i++) card[i].picture.data = card[i].face_picture.data = NULL;
    cards = 0;
}

static void empty_note(const char *icon, const char *text)
{
    int h = page_height() - (keys_on ? KEYS_H : 0) - 60;
    lv_obj_t *b = box(grid, 0, 0, PAGE_W - 2 * GAP, h < 150 ? 150 : h, C_BG, 0);
    lv_obj_t *i = label(b, icon, i_huge, C_FAINT), *t = label(b, text, f_text, C_DIM);
    lv_obj_align(i, LV_ALIGN_CENTER, 0, -36);
    lv_obj_align(t, LV_ALIGN_CENTER, 0, 40);
}

/* The shapes of cards while YouTube is being asked. */
static void waiting_cards(int count)
{
    for (soons = 0; soons < count; soons++) {
        lv_obj_t *all = soon[soons] = box(grid, 0, 0, CARD_W, CARD_H, C_BG, 0);
        box(all, 0, 0, CARD_W, UI_PICTURE_H, C_PANEL, 14);
        box(all, 2, UI_PICTURE_H + 12, UI_FACE, UI_FACE, C_PANEL, UI_FACE / 2);
        box(all, UI_FACE + 14, UI_PICTURE_H + 14, 270, 20, C_PANEL, 6);
        box(all, UI_FACE + 14, UI_PICTURE_H + 46, 170, 16, C_PANEL, 6);
    }
}

/* ---- YouTube ---- */
static void ask(struct found *f, const char *words, enum ui_list from)
{
    if (asking && asking != f && asking->state == UI_SEARCHING) { asking->state = UI_NO_ANSWER; asking->at = lv_tick_get() - AGAIN_MS; }
    if (asking) asking->more = 0;
    asking = f; f->state = UI_SEARCHING; f->count = f->empty = 0; f->from = from;
    lv_free(f->next); f->next = NULL;
    host->search(words, from);
}

static void ask_topic(void) { ask(feed + chosen, topic[chosen].words[english], topic[chosen].from); }

static void show_found(const struct found *f)
{
    for (int i = 0; i < f->count; i++) add_card(f->v[i]);
    if (f->state == UI_SEARCHING) waiting_cards(6);
    else if (f->more) waiting_cards(3 + (3 - f->count % 3) % 3);
    else if (!f->count && f->state >= 0 && f == &of_channel) empty_note(IC_PERSON, TR("На цьому каналі немає звичайних відео", "This channel has no ordinary videos"));
    else if (!f->count && f->state >= 0 && f == &watched) empty_note(IC_HISTORY, TR("Історія цього акаунта порожня або вимкнена в YouTube", "The history of this account is empty or turned off"));
    else if (!f->count && f->state >= 0 && f < feed + POPULAR && f >= feed)
        empty_note(IC_PERSON, f == feed ? TR("YouTube поки нічого не радить цьому акаунту", "YouTube has no suggestions for this account yet")
                                        : TR("Нових відео з підписок немає", "No new videos from your subscriptions"));
    else if (!f->count) empty_note(f->state == UI_NO_ANSWER ? IC_ERROR : IC_SEARCH,
                                   f->state == UI_NO_ANSWER ? TR("Немає зв'язку з YouTube. Перевірте Wi-Fi", "No connection to YouTube. Check the Wi-Fi") : TR("Нічого не знайдено", "Nothing found"));
}

static void search_again(void);
static void account_changed(const struct ui_account *now);
static void code_left(void);
static void channel_head(void);
static void ask_channel(void);

static int history_of_account(void) { return section == S_HISTORY && account.state == ACCOUNT_IN && !only_here; }
static void ask_history(void) { ask(&watched, "", UI_WATCHED); }

/* The list that is on the screen, or NULL. */
static struct found *on_screen(void)
{
    if (section == S_HOME) return feed + chosen;
    if (section == S_CHANNEL) return &of_channel;
    if (section == S_SEARCH) return *query && !strcmp(query, asked) && !keys_on ? &hits : NULL;
    return history_of_account() ? &watched : NULL;
}

/* Asks for the next page a while before the end of the list comes into sight. */
static void go_on(void)
{
    struct found *f = on_screen();
    if (!f || f->state < 0 || f->more || !f->next || f->count >= MOST || lv_tick_elaps(f->at) < f->pause) return;
    if (lv_obj_get_scroll_bottom(grid) > NEAR || (asking && asking != f && asking->state == UI_SEARCHING)) return;
    if (asking) asking->more = 0;
    asking = f; f->more = 1;
    if (f->count) waiting_cards(3 + (3 - f->count % 3) % 3);
    host->more(f->next, f->from);
}

/* The answer: a new list (n: how many, or why not), or the next page of one. */
static void take(struct found *f, const struct ui_result *list, int n)
{
    static char next[UI_NEXT];
    int first = !f->more, before = f->count;
    f->more = 0; f->at = lv_tick_get();
    if (first) f->state = n;
    f->pause = n < 0 ? AGAIN_MS : 300;                          /* no answer: the same page once more, later */
    if (n >= 0) {
        for (int i = 0; i < n && f->count < MOST; i++) {
            int twice = 0, v = ui_add_video(list[i].path, list[i].title, list[i].channel, list[i].about, list[i].face, list[i].seconds);
            for (int k = 0; k < f->count; k++) twice |= f->v[k] == v;
            if (v >= 0 && *list[i].owner) lv_strlcpy(video[v].owner, list[i].owner, sizeof video[v].owner);
            if (v >= 0 && !twice) f->v[f->count++] = v;
        }
        f->empty = f->count == before ? f->empty + 1 : 0;       /* pages of nothing but shorts: not for ever */
        lv_free(f->next); f->next = NULL;
        if (host->next(next, sizeof next) > 0 && f->empty < 4 && (f->next = lv_malloc(strlen(next) + 1))) strcpy(f->next, next);
    }
    if (f == &of_channel && first && n >= 0) {
        struct ui_channel is;
        host->channel(&is);
        if (*is.id) lv_strlcpy(video[channel_video].owner, is.id, sizeof is.id);
        if (*is.name) channel = is;
        if (section == S_CHANNEL) channel_head();
    }
    if (f != on_screen()) { if (f == &hits && first && section == S_SEARCH) search_again(); return; }
    if (first) { if (f == &hits) search_again(); else { drop_cards(); show_found(f); } return; }
    if (!before) { drop_cards(); show_found(f); return; }
    for (int i = before; i < f->count; i++) add_card(f->v[i]);
    for (int i = 0; i < soons; i++) lv_obj_delete(soon[i]);
    soons = 0;
}

/* Looks whether YouTube has answered. */
static void look(lv_timer_t *t)
{
    static struct ui_result list[FOUND];
    (void)t;
    int n = asking && (asking->state == UI_SEARCHING || asking->more) ? host->found(list, FOUND) : UI_SEARCHING;
    if (n != UI_SEARCHING) take(asking, list, n);
    struct ui_account now;
    host->account(&now);
    if (now.state != account.state || strcmp(now.code, account.code) || now.note != account.note) account_changed(&now);
    else if (code_time && now.seconds != account.seconds) { account = now; code_left(); }
    /* the first page tries by itself: the Wi-Fi may come later */
    if (section == S_HOME && !player_is_full() && feed[chosen].state == UI_NO_ANSWER && lv_tick_elaps(feed[chosen].at) >= AGAIN_MS) ask_topic();
    if (history_of_account() && !player_is_full() && watched.state == UI_NO_ANSWER && lv_tick_elaps(watched.at) >= AGAIN_MS) ask_history();
    if (section == S_CHANNEL && !player_is_full() && of_channel.state == UI_NO_ANSWER && lv_tick_elaps(of_channel.at) >= AGAIN_MS) ask_channel();
    if (!player_is_full()) { go_on(); look_for_pictures(); }
}

/* ---- search ---- */
/* A key's text is what it types; the ones below do something else. */
#define K_123 "123"
#define K_UK "УКР"
#define K_EN "ENG"
#define K_SPACE " "
#define K_DONE IC_SEARCH
static const char *const keys_uk[] = {
    "й", "ц", "у", "к", "е", "н", "г", "ш", "щ", "з", "х", "ї", "\n",
    "ф", "і", "в", "а", "п", "р", "о", "л", "д", "ж", "є", "ґ", "\n",
    "'", "я", "ч", "с", "м", "и", "т", "ь", "б", "ю", IC_ERASE, "\n",
    K_123, K_EN, K_SPACE, K_DONE, ""};
static const char *const keys_en[] = {
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n",
    "a", "s", "d", "f", "g", "h", "j", "k", "l", "\n",
    "z", "x", "c", "v", "b", "n", "m", "-", IC_ERASE, "\n",
    K_123, K_UK, K_SPACE, K_DONE, ""};
static const char *const keys_123[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n",
    "@", "#", "&", "+", "-", "=", "/", ":", ";", "\"", "\n",
    ".", ",", "?", "!", "(", ")", "_", "%", IC_ERASE, "\n",
    K_EN, K_UK, K_SPACE, K_DONE, ""};
static const char *const *const key_maps[] = {keys_uk, keys_en, keys_123};

static void set_keys(int mode)
{
    keys_mode = mode;
    lv_buttonmatrix_set_map(keys, key_maps[mode]);
    uint32_t n = 0, last;
    for (const char *const *k = key_maps[mode]; **k; k++) if (strcmp(*k, "\n")) n++;
    last = n - 1;
    lv_buttonmatrix_clear_button_ctrl_all(keys, LV_BUTTONMATRIX_CTRL_CHECKED);
    lv_buttonmatrix_set_button_width(keys, last - 4, 2);        /* erase */
    lv_buttonmatrix_set_button_width(keys, last - 3, 2);
    lv_buttonmatrix_set_button_width(keys, last - 2, 2);
    lv_buttonmatrix_set_button_width(keys, last - 1, 7);        /* space */
    lv_buttonmatrix_set_button_width(keys, last, 3);
    lv_buttonmatrix_set_button_ctrl(keys, last, LV_BUTTONMATRIX_CTRL_CHECKED);          /* only for its colour */
}

static void show_keys(int yes)
{
    keys_on = yes;
    lv_obj_set_hidden(keys, !yes);
    page_resize();
}

static void find_now(void)
{
    if (query[strspn(query, " ")]) {
        show_keys(0);
        data_searched(query);
        if (strcmp(query, asked) || hits.state < 0) { strcpy(asked, query); ask(&hits, query, UI_WORDS); }
    }
    search_again();
}

static void recent_clicked(lv_event_t *e)
{
    lv_strlcpy(query, recent[(intptr_t)lv_event_get_user_data(e)], sizeof query);
    lv_textarea_set_text(field, query);
    find_now();
}

/* While typing: the unit's own files. What YouTube has found belongs to the words it was asked for. */
static void search_again(void)
{
    drop_cards();
    lv_obj_scroll_to_y(grid, 0, LV_ANIM_OFF);
    int same = *query && !strcmp(query, asked);
    if (!*query) {
        for (int i = 0; i < recent_count; i++) {
            lv_obj_t *row = box(grid, 0, 0, PAGE_W - 2 * GAP, 60, C_BG, 12);
            lv_obj_set_style_bg_color(row, rgb(C_FIELD), LV_STATE_PRESSED);
            lv_obj_align(label(row, IC_HISTORY, i_small, C_DIM), LV_ALIGN_LEFT_MID, 14, 0);
            line(row, recent[i], f_text, C_TEXT, 66, (60 - lv_font_get_line_height(f_text)) / 2, PAGE_W - 160, 1);
            on_click(row, recent_clicked, i);
        }
        lv_obj_set_style_pad_row(grid, recent_count ? 0 : GAP, 0);
        if (!recent_count) empty_note(IC_SEARCH, TR("Що шукаємо?", "What are we looking for?"));
        return;
    }
    lv_obj_set_style_pad_row(grid, GAP, 0);
    for (int v = 0; v < videos; v++)
        if (!on_youtube(v) && (contains(video[v].title, query) || contains(video[v].channel, query))) add_card(v);
    if (same) { if (hits.count || !cards) show_found(&hits); }
    else if (!cards) empty_note(IC_SEARCH, TR("Натисніть червону кнопку з лупою", "Tap the red search key"));
}

static void key_pressed(lv_event_t *e)
{
    (void)e;
    uint32_t id = lv_buttonmatrix_get_selected_button(keys);
    if (id == LV_BUTTONMATRIX_BUTTON_NONE) return;
    const char *k = lv_buttonmatrix_get_button_text(keys, id);
    if (!k) return;
    if (!strcmp(k, K_123)) { set_keys(2); return; }
    if (!strcmp(k, K_UK)) { set_keys(0); return; }
    if (!strcmp(k, K_EN)) { set_keys(1); return; }
    if (!strcmp(k, K_DONE)) { find_now(); return; }
    int before = *query != 0;
    if (!strcmp(k, IC_ERASE)) lv_textarea_delete_char(field);
    else lv_textarea_add_text(field, k);
    lv_strlcpy(query, lv_textarea_get_text(field), sizeof query);
    if (before && *query && !cards) return;                     /* nothing to change: typing stays quick */
    search_again();
}

static void field_clicked(lv_event_t *e) { (void)e; show_keys(1); }
static void field_cleared(lv_event_t *e) { (void)e; query[0] = 0; lv_textarea_set_text(field, ""); show_keys(1); search_again(); }

static void search_page(void)
{
    field = lv_textarea_create(head);
    lv_obj_remove_style_all(field);
    lv_obj_set_pos(field, GAP, 9);
    lv_obj_set_size(field, 800, 54);
    lv_obj_set_style_bg_color(field, rgb(C_FIELD), 0);
    lv_obj_set_style_bg_opa(field, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(field, 27, 0);
    lv_obj_set_style_pad_left(field, 64, 0); lv_obj_set_style_pad_right(field, 70, 0);
    lv_obj_set_style_pad_ver(field, (54 - lv_font_get_line_height(f_text)) / 2, 0);
    lv_obj_set_style_text_font(field, f_text, 0);
    lv_obj_set_style_text_color(field, rgb(C_TEXT), 0);
    lv_obj_set_style_text_color(field, rgb(C_DIM), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_border_color(field, rgb(C_BLUE), LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_side(field, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(field, 3, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_textarea_set_one_line(field, true);
    lv_textarea_set_max_length(field, 40);
    lv_textarea_set_placeholder_text(field, TR("Пошук на YouTube", "Search YouTube"));
    lv_textarea_set_text(field, query);
    lv_obj_add_state(field, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(field, field_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_set_pos(label(head, IC_SEARCH, i_small, C_DIM), GAP + 20, 9 + (54 - lv_font_get_line_height(i_small)) / 2);
    icon_button(head, IC_CLOSE, i_small, GAP + 800 - 64, 9, 64, 54, field_cleared, 0);

    keys_on = !*query;
    grid = scroll_area();
    keys = lv_buttonmatrix_create(page);
    lv_obj_remove_style_all(keys);
    lv_obj_set_pos(keys, 0, page_height() - KEYS_H);
    lv_obj_set_size(keys, PAGE_W, KEYS_H);
    lv_obj_set_style_bg_color(keys, rgb(C_PANEL), 0);
    lv_obj_set_style_bg_opa(keys, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(keys, 10, 0);
    lv_obj_set_style_pad_gap(keys, 8, 0);
    lv_obj_set_style_text_font(keys, f_title, LV_PART_ITEMS);
    lv_obj_set_style_text_color(keys, rgb(C_TEXT), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keys, rgb(0x303030), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(keys, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_radius(keys, 10, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keys, rgb(C_RED), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(keys, rgb(C_FAINT), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_add_event_cb(keys, key_pressed, LV_EVENT_VALUE_CHANGED, NULL);
    set_keys(keys_mode);
    show_keys(keys_on);
    search_again();
}

/* ---- options ---- */
static lv_obj_t *option(const char *icon, uint32_t color, const char *name, const char *about)
{
    lv_obj_t *row = box(grid, 0, 0, PAGE_W - 2 * GAP, 88, C_PANEL, 14), *round = box(row, 20, 20, 48, 48, color, 24);
    lv_obj_center(label(round, icon, i_small, 0xffffff));
    int two = *about != 0, h = lv_font_get_line_height(f_text);
    line(row, name, f_text, C_TEXT, 92, two ? 14 : (88 - h) / 2, 560, 1);
    if (two) line(row, about, f_small, C_DIM, 92, 46, PAGE_W - 2 * GAP - 340, 1);
    return row;
}

static void counter_changed(lv_event_t *e) { (void)e; if (set.counter) lv_sysmon_show_performance(NULL); else lv_sysmon_hide_performance(NULL); }

enum { CLEAR_HISTORY = 1, CLEAR_STARS, CLEAR_SEARCHES, SIGN_OFF };
static void clear_clicked(lv_event_t *e)
{
    int what = (int)(intptr_t)lv_event_get_user_data(e);
    if (sure != what) sure = what;                              /* the first touch only asks */
    else {
        sure = 0;
        if (what == CLEAR_HISTORY) { for (int i = 0; i < seen_count; i++) video[seen[i]].at = 0; seen_count = 0; }
        if (what == CLEAR_STARS) for (int v = 0; v < videos; v++) video[v].star = 0;
        if (what == CLEAR_SEARCHES) recent_count = 0;
        if (what == SIGN_OFF) host->sign(SIGN_OUT);
        data_changed();
    }
    int y = lv_obj_get_scroll_y(grid);
    show_section(S_OPTIONS);
    lv_obj_update_layout(grid);
    lv_obj_scroll_to_y(grid, y, LV_ANIM_OFF);
}

static void clear_button(lv_obj_t *row, int what, int count)
{
    lv_obj_t *b = pill(row, !count ? TR("Порожньо", "Empty") : sure == what ? TR("Точно?", "Sure?") : TR("Очистити", "Clear"), 0, clear_clicked, what);
    if (sure == what) lv_obj_set_style_bg_color(b, rgb(0xb3261e), 0);
    if (!count) { lv_obj_set_clickable(b, false); lv_obj_set_style_text_color(lv_obj_get_child(b, 0), rgb(C_FAINT), 0); lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0); }
    lv_obj_align(b, LV_ALIGN_RIGHT_MID, -20, 0);
}

static void quality_clicked(lv_event_t *e) { host->quality((int)(intptr_t)lv_event_get_user_data(e)); data_changed(); show_section(S_OPTIONS); }

static void language_clicked(lv_event_t *e) { set.language = (int)(intptr_t)lv_event_get_user_data(e); data_changed(); show_section(S_OPTIONS); }

/* ---- the account ---- */
static void sign_clicked(lv_event_t *e) { host->sign((enum ui_sign)(intptr_t)lv_event_get_user_data(e)); host->account(&account); show_section(S_OPTIONS); }

static void code_left(void)
{
    char t[12], text[120];
    clock_text(t, account.seconds);
    lv_snprintf(text, sizeof text, TR("Код діє ще %s. Чекаю на підтвердження", "The code is good for %s. Waiting for your phone"), t);
    set_text(code_time, text);
}

/* Instead of the options while the phone is awaited. */
static void sign_in_page(void)
{
    int h = page_height() - 12;
    grid = box(page, GAP, 6, PAGE_W - 2 * GAP, h, C_PANEL, 18);
    if (account.state == ACCOUNT_ASKING) {
        lv_obj_align(label(grid, TR("Питаю YouTube про код...", "Asking YouTube for a code..."), f_title, C_DIM), LV_ALIGN_CENTER, 0, -40);
    } else {
        const char *address = account.address;
        if (!strncmp(address, "https://", 8)) address += 8;
        if (!strncmp(address, "www.", 4)) address += 4;
        int x = 40, y = h < 500 ? 12 : 34, w = 660, size = h < 500 ? 260 : 300;
        line(grid, TR("1. Відкрийте на телефоні або наведіть камеру", "1. Open this on your phone, or scan the picture"), f_text, C_DIM, x, y, w, 1);
        line(grid, address, f_big, C_TEXT, x, y + 34, w, 1);
        line(grid, TR("2. Введіть там код", "2. Enter the code there"), f_text, C_DIM, x, y + 98, w, 1);
        lv_obj_t *plate = box(grid, x, y + 134, 480, 96, C_FIELD, 16), *code = label(plate, account.code, f_big, C_TEXT);
        lv_obj_set_style_text_letter_space(code, 5, 0);
        lv_obj_set_style_transform_scale(code, 330, 0);
        lv_obj_set_style_transform_pivot_x(code, lv_pct(50), 0); lv_obj_set_style_transform_pivot_y(code, lv_pct(50), 0);
        lv_obj_center(code);
        line(grid, TR("3. Оберіть акаунт і дозвольте доступ", "3. Choose the account and allow access"), f_text, C_DIM, x, y + 252, w, 1);
        code_time = line(grid, "", f_small, C_BLUE, x, y + 290, w, 1);
        code_left();
        line(grid, TR("Google назве це з'єднання «YouTube TV». Пароль сюди не потрапляє. Вийти можна тут, в опціях, або в налаштуваннях Google.",
                      "Google calls this connection \"YouTube TV\". Your password never gets here. Sign out in these options, or in your Google settings."),
             f_small, C_DIM, x, y + 324, w, 3);
        lv_obj_t *white = box(grid, PAGE_W - 2 * GAP - size - 50, y, size, size, 0xffffff, 16), *qr = lv_qrcode_create(white);
        lv_qrcode_set_size(qr, size - 36);
        lv_qrcode_set_dark_color(qr, rgb(0)); lv_qrcode_set_light_color(qr, rgb(0xffffff));
        lv_qrcode_update(qr, account.address, strlen(account.address));
        lv_obj_center(qr);
    }
    lv_obj_t *b = pill(grid, TR("Скасувати", "Cancel"), 0, sign_clicked, SIGN_STOP);
    lv_obj_align(b, LV_ALIGN_BOTTOM_RIGHT, -50, h < 500 ? -10 : -30);
}

static const char *note_text(enum ui_note n)
{
    switch (n) {
    case NOTE_NO_NET: return TR("Немає зв'язку з YouTube. Перевірте Wi-Fi", "No connection to YouTube. Check the Wi-Fi");
    case NOTE_NO_CODE: return TR("YouTube не дав коду, спробуйте пізніше", "YouTube gave no code, try later");
    case NOTE_CODE_OVER: return TR("Час коду минув, спробуйте ще раз", "The code has run out, try again");
    case NOTE_CODE_BAD: return TR("Код більше не дійсний, спробуйте ще раз", "The code is no longer valid, try again");
    case NOTE_DENIED: return TR("Вхід відхилено на телефоні", "The sign-in was refused on the phone");
    case NOTE_REVOKED: return TR("Google скасував цей вхід, увійдіть ще раз", "Google has ended this sign-in, sign in again");
    case NOTE_NOT_TOLD: return TR("Ключ видалено тут. Скасуйте ще «YouTube TV» на myaccount.google.com", "Signed out here. Also remove \"YouTube TV\" at myaccount.google.com");
    default: return "";
    }
}

static void account_row(void)
{
    int in = account.state == ACCOUNT_IN;
    lv_obj_t *row = option(IC_PERSON, 0xff0033, in && *account.name ? account.name : TR("Акаунт YouTube", "YouTube account"),
                           account.note ? note_text(account.note) : in ? TR("Рекомендації, підписки й історія. Перегляди з авто туди не йдуть", "Suggestions, subscriptions, history. What you watch here is not added")
                               : TR("Ваші рекомендації, підписки й історія. Вхід кодом із телефона", "Your suggestions, subscriptions and history. Sign in with your phone"));
    lv_obj_t *b = in ? pill(row, sure == SIGN_OFF ? TR("Точно?", "Sure?") : TR("Вийти", "Sign out"), 0, clear_clicked, SIGN_OFF) : pill(row, TR("Увійти", "Sign in"), 1, sign_clicked, SIGN_IN);
    if (in && sure == SIGN_OFF) lv_obj_set_style_bg_color(b, rgb(0xb3261e), 0);
    lv_obj_align(b, LV_ALIGN_RIGHT_MID, -20, 0);
}

static void account_changed(const struct ui_account *now)
{
    int was = account.state == ACCOUNT_IN, is = now->state == ACCOUNT_IN;
    account = *now;
    if (was != is) {
        for (int i = 0; i < POPULAR; i++) { feed[i].state = UI_NO_ANSWER; feed[i].count = feed[i].more = 0; feed[i].at = lv_tick_get() - AGAIN_MS; }
        watched.state = UI_NO_ANSWER; watched.count = watched.more = 0; watched.at = lv_tick_get() - AGAIN_MS; only_here = 0;
        if (is) chosen = 0; else if (chosen < POPULAR) chosen = POPULAR;
        if (is && section == S_OPTIONS) { show_section(S_HOME); return; }
    }
    if (section == S_OPTIONS || ((section == S_HOME || section == S_HISTORY) && was != is)) show_section(section);
}

static void options_page(void)
{
    char text[160];
    if (account.state == ACCOUNT_ASKING || account.state == ACCOUNT_CODE) { sign_in_page(); return; }
    grid = scroll_area();
    lv_obj_set_style_pad_row(grid, 10, 0);
    account_row();
    lv_obj_t *row = option(IC_QUALITY, 0x1a73e8, TR("Якість відео", "Video quality"), "");
    for (int i = 0; i < 4; i++) {
        lv_obj_t *p = pill(row, quality_name(qualities[i]), host->quality(0) == qualities[i], quality_clicked, qualities[i]);
        lv_obj_set_width(p, 126);
        lv_obj_align(p, LV_ALIGN_RIGHT_MID, -20 - (3 - i) * 136, 0);
    }
    row = option(IC_VOICE, 0xd9534f, TR("Мова звуку", "Audio language"), TR("Якщо у відео є переклад", "If the video has a translation"));
    for (int i = 0; i < 3; i++) {
        lv_obj_t *p = pill(row, i == 1 ? TR("Українська", "Ukrainian") : i ? TR("Англійська", "English") : TR("Оригінал", "Original"), set.language == i, language_clicked, i);
        lv_obj_set_width(p, 172);
        lv_obj_align(p, LV_ALIGN_RIGHT_MID, -20 - (2 - i) * 182, 0);
    }
    row = option(IC_GLOBE, 0x1a73e8, TR("Мова застосунку", "App language"), "");
    for (int i = 0; i < 3; i++) {
        lv_obj_t *p = pill(row, i == 1 ? "Українська" : i ? "English" : TR("Як у блоці", "Same as car"), set.screens == i, screens_clicked, i);
        lv_obj_set_width(p, 172);
        lv_obj_align(p, LV_ALIGN_RIGHT_MID, -20 - (2 - i) * 182, 0);
    }
    int x = PAGE_W - 2 * GAP - 20 - 84;
    switch_on(option(IC_LIST, 0x8e44ec, TR("Вмикати наступне", "Play the next one"), TR("Після кінця відео, за 5 секунд", "5 seconds after a video ends")), x, 22, &set.autoplay, NULL);
    switch_on(option(IC_REPLAY, 0x0f9d58, TR("Продовжувати з того ж місця", "Continue where you stopped"), TR("Недодивлене відео починається там, де його спинили", "An unfinished video starts where you left it")), x, 22, &set.resume, NULL);
    switch_on(option(IC_FIT, 0x12a4af, TR("Відео на весь екран", "Fill the screen"), TR("Без чорних смуг, краї трохи обрізані", "No black bars, the edges are cut a little")), x, 22, &set.fill, NULL);
    lv_snprintf(text, sizeof text, TR("Відео: %d", "Videos: %d"), seen_count);
    clear_button(option(IC_HISTORY, 0x607d8b, TR("Історія в цьому авто", "History in this car"), text), CLEAR_HISTORY, seen_count);
    lv_snprintf(text, sizeof text, TR("Відео: %d", "Videos: %d"), data_stars());
    clear_button(option(IC_STAR, 0xe8a200, TR("Обране", "Favourites"), text), CLEAR_STARS, data_stars());
    lv_snprintf(text, sizeof text, TR("Запитів: %d", "Searches: %d"), recent_count);
    clear_button(option(IC_SEARCH, 0x607d8b, TR("Історія пошуку", "Search history"), text), CLEAR_SEARCHES, recent_count);
    switch_on(option(IC_SPEED, 0x607d8b, TR("Лічильник кадрів", "Frame counter"), TR("Швидкість малювання й навантаження в кутку екрана", "Drawing speed and load in the corner of the screen")), x, 22, &set.counter, counter_changed);
    lv_snprintf(text, sizeof text, "FFmpeg (LGPL), LVGL %d.%d.%d (MIT), Montserrat (OFL), Material Icons (Apache 2.0)",
                LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH);
    option(IC_INFO, 0x607d8b, "MIBTube 1.0.0", text);
}

/* ---- frame ---- */
static void topic_clicked(lv_event_t *e)
{
    int t = (int)(intptr_t)lv_event_get_user_data(e);
    if (t == chosen && feed[t].state != UI_SEARCHING) feed[t].state = UI_NO_ANSWER;    /* once more: look anew */
    chosen = t;
    show_section(S_HOME);
}

static void home_page(void)
{
    static int chips_x;
    lv_obj_t *chips = box(head, 0, 0, PAGE_W - 210, TOP, C_BG, 0), *on = NULL;
    lv_obj_set_scrollable(chips, true);
    lv_obj_set_scroll_dir(chips, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(chips, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(chips, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_left(chips, GAP, 0); lv_obj_set_style_pad_top(chips, 11, 0); lv_obj_set_style_pad_column(chips, 10, 0);
    for (int i = account.state == ACCOUNT_IN ? 0 : POPULAR; i < TOPICS; i++) { lv_obj_t *p = pill(chips, topic[i].name[english], i == chosen, topic_clicked, i); if (i == chosen) on = p; }
    lv_obj_update_layout(chips);
    lv_obj_scroll_to_x(chips, chips_x, LV_ANIM_OFF);
    if (on) lv_obj_scroll_to_view(on, LV_ANIM_OFF);
    chips_x = lv_obj_get_scroll_x(chips);

    grid = scroll_area();
    struct found *f = feed + chosen;
    if (f->state == UI_NO_ANSWER || (f->state >= 0 && lv_tick_elaps(f->at) > OLD_MS)) ask_topic();
    show_found(f);
}

static void history_clicked(lv_event_t *e)
{
    int here = (int)(intptr_t)lv_event_get_user_data(e);
    if (!here && !only_here && watched.state != UI_SEARCHING) watched.state = UI_NO_ANSWER;     /* once more: look anew */
    only_here = here;
    show_section(S_HISTORY);
}

static void history_page(void)
{
    if (account.state == ACCOUNT_IN)
        for (int i = 0; i < 2; i++) lv_obj_set_pos(pill(head, i ? TR("У цьому авто", "In this car") : TR("З акаунта", "Account"), only_here == i, history_clicked, i), i ? 370 : 200, 11);
    grid = scroll_area();
    if (!history_of_account()) { for (int n = 0; n < seen_count; n++) add_card(seen[n]); return; }
    if (watched.state == UI_NO_ANSWER || (watched.state >= 0 && lv_tick_elaps(watched.at) > FRESH_MS)) ask_history();
    show_found(&watched);
}

/* ---- a channel ---- */
static void back_clicked(lv_event_t *e)
{
    (void)e;
    show_section(back_to);
    if (!grid) return;
    lv_obj_update_layout(grid);
    lv_obj_scroll_to_y(grid, back_y, LV_ANIM_OFF);
}

static void channel_head(void)
{
    lv_obj_clean(head);
    channel_picture.data = NULL;
    icon_button(head, IC_LEFT, i_text, 4, 2, 76, TOP - 4, back_clicked, 0);
    channel_face = box(head, 92, (TOP - UI_FACE) / 2, UI_FACE, UI_FACE, video[channel_video].shade, UI_FACE / 2);
    lv_obj_set_clickable(channel_face, false);
    round_letter(channel_face, channel.name);
    int two = *channel.about != 0, h = lv_font_get_line_height(f_title);
    line(head, channel.name, f_title, C_TEXT, 152, two ? 5 : (TOP - h) / 2, 780, 1);
    if (two) line(head, channel.about, f_small, C_DIM, 152, 5 + h, 780, 1);
}

static void ask_channel(void) { ask(&of_channel, *video[channel_video].owner ? video[channel_video].owner : video[channel_video].path, UI_CHANNEL); }

static void channel_page(void)
{
    channel_head();
    grid = scroll_area();
    if (of_channel.state == UI_NO_ANSWER) ask_channel();
    show_found(&of_channel);
}

void channel_open(int v)
{
    if (v < 0 || !on_youtube(v)) return;
    if (section != S_CHANNEL) { back_to = section; back_y = grid ? lv_obj_get_scroll_y(grid) : 0; }
    else if (*video[v].owner && !strcmp(video[v].owner, channel.id) && of_channel.state >= 0) return;       /* it is on already */
    channel_video = v;
    memset(&channel, 0, sizeof channel);
    lv_strlcpy(channel.id, video[v].owner, sizeof channel.id);
    lv_strlcpy(channel.name, video[v].channel, sizeof channel.name);
    lv_strlcpy(channel.face, video[v].face, sizeof channel.face);
    if (asking == &of_channel) { asking = NULL; of_channel.more = 0; }     /* the answer for another one is not wanted */
    of_channel.state = UI_NO_ANSWER;
    show_section(S_CHANNEL);
}

static void show_section(int s)
{
    const char *const title[] = {"", "", TR("Обране", "Favourites"), TR("Історія", "History"), TR("Опції", "Options"), ""};
    if (s != S_OPTIONS) sure = 0;
    section = s;
    for (int i = 0; i < SECTIONS; i++)
        for (int k = 0; k < 2; k++) lv_obj_set_style_text_color(lv_obj_get_child(side[i], k), rgb(i == s ? C_TEXT : C_DIM), 0),
                                    lv_obj_set_style_bg_opa(side[i], i == s ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    drop_cards();
    lv_obj_clean(page); lv_obj_clean(head);
    field = keys = grid = code_time = channel_face = NULL; keys_on = 0;
    if (*title[s]) lv_obj_set_pos(label(head, title[s], f_big, C_TEXT), GAP + 4, (TOP - lv_font_get_line_height(f_big)) / 2);
    if (s == S_HOME) home_page();
    else if (s == S_CHANNEL) channel_page();
    else if (s == S_SEARCH) search_page();
    else if (s == S_OPTIONS) options_page();
    else {
        if (s == S_HISTORY) history_page();
        else grid = scroll_area();
        if (s == S_STARS) for (int v = videos - 1; v >= 0; v--) if (video[v].star) add_card(v);
        if (!cards && !history_of_account()) empty_note(s == S_HISTORY ? IC_HISTORY : IC_STAR_OFF,
                               s == S_HISTORY ? TR("Тут будуть переглянуті відео", "The videos you watch will be here") : TR("Позначте відео зіркою, і воно з'явиться тут", "Mark a video with the star and it will be here"));
    }
}

void page_again(void)
{
    if (!grid || section == S_OPTIONS || !cards) return;
    int y = lv_obj_get_scroll_y(grid);
    if (section == S_SEARCH) search_again();
    else if (section == S_HOME) { drop_cards(); show_found(feed + chosen); }      /* the same list: only the red lines are new */
    else if (on_screen()) { drop_cards(); show_found(on_screen()); }
    else show_section(section);
    lv_obj_update_layout(grid);
    lv_obj_scroll_to_y(grid, y, LV_ANIM_OFF);
}

static void side_clicked(lv_event_t *e) { show_section((int)(intptr_t)lv_event_get_user_data(e)); }
static void quit_clicked(lv_event_t *e) { (void)e; host->quit(); }

static void each_second(lv_timer_t *t)
{
    (void)t;
    char now[8];
    host->clock(now);
    set_text(clock_label, now);
    data_tick();
}

void ui_leave(void) { data_save(); }

static lv_font_t *font(int icons, int size)
{
    return icons ? lv_tiny_ttf_create_data_ex(font_icons, font_icons_end - font_icons, size, LV_FONT_KERNING_NONE, 256)
                 : lv_tiny_ttf_create_data_ex(font_text, font_text_end - font_text, size, LV_FONT_KERNING_NONE, 256);
}

/* Icons fill the whole height above the line that letters stand on: a little lower, and they look centred beside them. */
static bool (*icon_glyph)(const lv_font_t *, lv_font_glyph_dsc_t *, uint32_t, uint32_t);
static bool lower_glyph(const lv_font_t *f, lv_font_glyph_dsc_t *d, uint32_t letter, uint32_t next)
{
    bool ok = icon_glyph(f, d, letter, next);
    d->ofs_y -= 5;
    return ok;
}

static const char *section_name(int s)
{
    return s == S_HOME ? TR("Головна", "Home") : s == S_SEARCH ? TR("Пошук", "Search") : s == S_STARS ? TR("Обране", "Favourites") :
           s == S_HISTORY ? TR("Історія", "History") : TR("Опції", "Options");
}

/* As the unit: Ukrainian for Ukrainian and Russian, English for the rest; Ukrainian when the unit does not tell. */
static void choose_language(void)
{
    const char *unit = host->language;
    english = set.screens ? set.screens == 2 : *unit && strncmp(unit, "uk", 2) && strncmp(unit, "ru", 2);
    host->speak(english);
}

static void screens_clicked(lv_event_t *e)
{
    int before = english;
    set.screens = (int)(intptr_t)lv_event_get_user_data(e);
    data_changed();
    choose_language();
    if (english != before) {
        for (int i = 0; i < TOPICS + 1; i++) {                  /* what YouTube has said was in the other language */
            struct found *f = i < TOPICS ? feed + i : &watched;
            f->state = UI_NO_ANSWER; f->count = f->more = 0; f->at = lv_tick_get() - AGAIN_MS;
        }
        asked[0] = 0; hits.more = 0;
        if (asking == &hits) asking = NULL;
        keys_mode = english;
        for (int i = 0; i < SECTIONS; i++) lv_label_set_text(lv_obj_get_child(side[i], 1), section_name(i));
        player_language();
    }
    show_section(S_OPTIONS);
}

void ui_create(const struct ui_host *h)
{
    static const char *const icon[SECTIONS] = {IC_HOME, IC_SEARCH, IC_STAR, IC_HISTORY, IC_SETTINGS};
    host = h;
    for (int i = 0; i < TOPICS; i++) { feed[i].state = UI_NO_ANSWER; feed[i].at = lv_tick_get() - AGAIN_MS; }
    watched.state = UI_NO_ANSWER; watched.at = lv_tick_get() - AGAIN_MS;
    f_small = font(0, 19); f_text = font(0, 23); f_title = font(0, 28); f_big = font(0, 32);
    i_small = font(1, 30); i_text = font(1, 40); i_big = font(1, 56); i_huge = font(1, 88);
    static lv_font_t among_letters;                             /* the erase key is an icon */
    among_letters = *i_small; icon_glyph = i_small->get_glyph_dsc; among_letters.get_glyph_dsc = lower_glyph;
    f_title->fallback = &among_letters;
    data_load();
    choose_language();
    keys_mode = english;
    host->account(&account);
    if (account.state == ACCOUNT_IN) chosen = 0;

    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, rgb(C_BG), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(screen, false);
    pages = box(screen, 0, 0, W, H, C_BG, 0);

    lv_obj_t *logo = box(pages, (RAIL - 58) / 2, 16, 58, 40, C_RED, 12);
    lv_obj_center(label(logo, IC_PLAY, i_small, 0xffffff));
    for (int i = 0; i < SECTIONS; i++) {
        side[i] = box(pages, 8, TOP + 4 + i * 112, RAIL - 16, 104, C_FIELD, 16);
        lv_obj_set_style_bg_opa(side[i], LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_set_style_bg_color(side[i], rgb(C_PRESS), LV_STATE_PRESSED);
        lv_obj_align(label(side[i], icon[i], i_text, C_DIM), LV_ALIGN_TOP_MID, 0, 14);
        lv_obj_align(label(side[i], section_name(i), f_small, C_DIM), LV_ALIGN_BOTTOM_MID, 0, -14);
        on_click(side[i], side_clicked, i);
    }
    head = box(pages, RAIL, 0, PAGE_W, TOP, C_BG, 0);
    clock_label = label(pages, "", f_text, C_DIM);
    lv_obj_align(clock_label, LV_ALIGN_TOP_RIGHT, -104, (TOP - lv_font_get_line_height(f_text)) / 2);
    icon_button(pages, IC_CLOSE, i_text, W - 88, 2, 84, TOP - 4, quit_clicked, 0);
    page = box(pages, RAIL, TOP, PAGE_W, H - TOP, C_BG, 0);
    if (!set.counter) lv_sysmon_hide_performance(NULL);
    show_section(S_HOME);
    player_create();
    lv_timer_create(each_second, 1000, NULL);
    lv_timer_create(player_tick, 100, NULL);
    lv_timer_create(look, 100, NULL);
    each_second(NULL);
}
