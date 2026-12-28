/*
 * The player: the whole screen with controls laid over the video, or a small one under the pages that plays on.
 * Touches on the whole screen: a tap shows and hides the controls, two quick ones at the side go 10 s back or on (more add
 * up), a finger drawn sideways looks for a place, drawn down makes the player small. The bar can be touched anywhere.
 * While looking for a place the video plays on; it jumps when the finger is lifted.
 */
#include "ui_kit.h"

enum { HIDE_MS = 4000, TWICE_MS = 320, JUMP_MS = 650, NEXT_S = 5, BAR_X = 40, BAR_W = W - 2 * BAR_X, BAR_Y = 566, SHEET_W = 480 };

static int on, small, playing = -1;                             /* on: there is a video */
static int around[AROUND], around_count;
static lv_obj_t *full, *controls, *middle, *play_icon, *star_icon, *time_label, *title_label, *about_label, *status, *to_channel;
static lv_obj_t *track, *loaded, *played, *knob, *scene, *scene_image, *scene_time, *wait_sign;
static lv_obj_t *poster, *mini_poster;                          /* the picture of the card, until the video begins */
static lv_image_dsc_t poster_picture;
static int opening;
static lv_obj_t *bubble, *bubble_icon, *bubble_text, *again, *sheet;
static lv_obj_t *mini, *mini_title, *mini_about, *mini_icon, *mini_bar;
static uint32_t touched, ended_at, waiting_since;
static int looking, target;                                     /* looking for a place: ms */
static int from_x, from_y, from_ms, moved, was_shown;           /* the finger on the video */
static int jump, jump_side;                                     /* ms that wait to be added */
static uint32_t jump_at, tap_at;
static int tap_side, stay;                                      /* stay: do not go on to the next video */
static enum ui_play state;
static int position;                                            /* ms */
static uint32_t scene_pixels[UI_SCENE_W * UI_SCENE_H];
static lv_image_dsc_t scene_picture, sheet_picture[AROUND];
static lv_obj_t *sheet_thumb[AROUND];

int player_is_mini(void) { return on && small; }
int player_is_full(void) { return on && !small; }

static int length(void) { int ms = host->length(); return ms > 0 ? ms : video[playing].seconds * 1000; }

/* ---- what is on the screen ---- */
static int shown(lv_obj_t *o) { return !lv_obj_is_hidden(o); }

enum ui_film ui_film(struct ui_rect *r, int *over, int *fill)
{
    *over = 0; *fill = set.fill;
    if (!on) return FILM_NONE;
    if (small) { *r = (struct ui_rect){RAIL, H - MINI + 4, (MINI - 4) * 16 / 9, MINI - 4}; *fill = 0; return FILM_MINI; }
    *r = (struct ui_rect){0, 0, W, H};
    *over = sheet || shown(scene) ? 2 : shown(poster) || shown(controls) || shown(bubble) || shown(wait_sign) || shown(scene) || sheet;
    return FILM_FULL;
}

static void show_controls(int yes)
{
    lv_obj_set_hidden(controls, !yes);
    touched = lv_tick_get();
}

/* The screens are transparent only while the video is under them: drawing without it is faster. */
static void set_size(int make_small)
{
    small = make_small;
    lv_obj_set_hidden(full, !on || small);
    lv_obj_set_hidden(mini, !on || !small);
    lv_obj_set_hidden(pages, on && !small);
    int clear = on && !small;
    lv_obj_set_style_bg_opa(lv_screen_active(), clear ? LV_OPA_TRANSP : LV_OPA_COVER, 0);
    lv_display_set_color_format(NULL, clear ? LV_COLOR_FORMAT_ARGB8888 : LV_COLOR_FORMAT_XRGB8888);
    lv_obj_invalidate(lv_screen_active());
    page_resize();
}

static void put_bar(int ms)
{
    int all = length(), x = all > 0 ? (int)((int64_t)ms * BAR_W / all) : 0, there = all > 0 ? (int)((int64_t)host->loaded() * BAR_W / all) : 0;
    if (x > BAR_W) x = BAR_W;
    if (x < 0) x = 0;
    if (there > BAR_W) there = BAR_W;
    int thick = looking ? 12 : 6, round = looking ? 36 : 24;
    lv_obj_set_pos(track, BAR_X, BAR_Y - thick / 2); lv_obj_set_size(track, BAR_W, thick);
    lv_obj_set_pos(loaded, BAR_X, BAR_Y - thick / 2); lv_obj_set_size(loaded, there > x ? there : x, thick);
    lv_obj_set_pos(played, BAR_X, BAR_Y - thick / 2); lv_obj_set_size(played, x, thick);
    lv_obj_set_pos(knob, BAR_X + x - round / 2, BAR_Y - round / 2); lv_obj_set_size(knob, round, round);
    char now[12], end[12], text[28];
    clock_text(now, ms / 1000); clock_text(end, all / 1000);
    lv_snprintf(text, sizeof text, "%s / %s", now, end);
    set_text(time_label, text);
    if (!looking) return;
    int left = BAR_X + x - (UI_SCENE_W + 6) / 2;
    if (left < 16) left = 16;
    if (left > W - 16 - UI_SCENE_W - 6) left = W - 16 - UI_SCENE_W - 6;
    int seen_there = host->scene(video[playing].path, ms, scene_pixels);
    if (seen_there) {
        picture_of(&scene_picture, scene_pixels, UI_SCENE_W, UI_SCENE_H);
        lv_image_set_src(scene_image, &scene_picture);
        lv_obj_invalidate(scene_image);
    }
    static int had_picture;
    if (seen_there) had_picture = 1; else if (!shown(scene)) had_picture = 0;
    lv_obj_set_hidden(scene_image, !had_picture);
    int high = had_picture ? UI_SCENE_H + 6 : 0;
    lv_obj_set_pos(scene, left, BAR_Y - 86 - high); lv_obj_set_size(scene, UI_SCENE_W + 6, high + 50);
    set_text(scene_time, now);
    lv_obj_align(scene_time, LV_ALIGN_BOTTOM_MID, 0, -6);
    lv_obj_set_hidden(scene, false);
}

static void set_looking(int yes)
{
    looking = yes;
    if (yes) { show_controls(1); lv_obj_set_hidden(bubble, true); }
    lv_obj_set_hidden(middle, yes);
    lv_obj_set_hidden(time_label, yes);                        /* the bubble tells it */
    lv_obj_set_hidden(scene, true);
    put_bar(yes ? target : position);
}

static int next_one(int step)                                   /* -1: there is none */
{
    int i = 0;
    while (i < around_count && around[i] != playing) i++;
    i += step;
    return i >= 0 && i < around_count && around[i] != playing ? around[i] : -1;
}

static void show_poster(void)
{
    const uint32_t *pixels = opening && on_youtube(playing) ? host->picture(video[playing].path) : NULL;
    if (pixels && poster_picture.data != (const uint8_t *)pixels) {
        picture_of(&poster_picture, pixels, UI_PICTURE_W, UI_PICTURE_H);
        lv_image_set_src(poster, &poster_picture); lv_image_set_src(mini_poster, &poster_picture);
    }
    lv_obj_set_hidden(poster, !pixels); lv_obj_set_hidden(mini_poster, !pixels);
}

static void show_state(void)
{
    char text[260] = "";
    state = host->state(&position);
    if (state != PLAY_LOADING && state != PLAY_WAITING) opening = 0;
    show_poster();
    if (jump) position += jump;
    if (position < 0) position = 0;
    if (video[playing].seconds <= 0 && host->length() > 0) video[playing].seconds = host->length() / 1000;
    int all = length(), failed = state == PLAY_FAILED, busy = state == PLAY_LOADING;
    if (all > 0 && position > all) position = all;
    if (!failed && state != PLAY_ENDED && position > 0) video[playing].at = position / 1000;
    if (state == PLAY_ENDED) video[playing].at = 0;
    if (!busy) waiting_since = lv_tick_get();
    int waits = busy && lv_tick_elaps(waiting_since) > 250;

    if (state != PLAY_ENDED) ended_at = 0;
    else if (!ended_at) { ended_at = lv_tick_get(); if (!ended_at) ended_at = 1; stay = !set.autoplay || next_one(1) < 0; if (!small) show_controls(1); data_changed(); }

    if (failed) lv_snprintf(text, sizeof text, "%s", video[playing].path[0] == '/' ? TR("Цей файл не відтворюється", "This file cannot be played") :
                            !on_youtube(playing) ? TR("Немає зв'язку або відео недоступне", "No connection, or the video is unavailable") :
                            *host->reason() ? host->reason() : TR("Немає зв'язку або YouTube не віддав це відео", "No connection, or YouTube refused this video"));
    else if (state == PLAY_WAITING) lv_snprintf(text, sizeof text, "%s", TR("Чекаю, поки авто віддасть звук", "Waiting for the car to hand over the sound"));
    else if (state == PLAY_ENDED && !stay) {
        int left = NEXT_S - (int)(lv_tick_elaps(ended_at) / 1000);
        if (left <= 0) { player_open(next_one(1), NULL, 0); return; }
        lv_snprintf(text, sizeof text, TR("Далі через %d: %s", "Next in %d: %s"), left, video[next_one(1)].title);
    }
    const char *icon = state == PLAY_ENDED ? IC_REPLAY : state == PLAY_PAUSED || failed ? IC_PLAY : IC_PAUSE;
    if (small) {
        set_text(mini_icon, icon);
        set_text(mini_about, *text ? text : video[playing].channel);
        lv_obj_set_width(mini_bar, all > 0 ? (int)((int64_t)position * PAGE_W / all) : 0);
        return;
    }
    set_text(status, text);
    set_text(play_icon, icon);
    lv_obj_set_hidden(play_icon, waits);
    lv_obj_set_hidden(again, !failed);
    if (!looking) lv_obj_set_hidden(middle, failed);
    lv_obj_set_hidden(wait_sign, !waits || looking || shown(bubble));
    static int star = -1;                                       /* setting a style draws again, also the same one */
    if (star != video[playing].star) {
        star = video[playing].star;
        set_text(star_icon, star ? IC_STAR : IC_STAR_OFF);
        lv_obj_set_style_text_color(star_icon, rgb(star ? 0xffc83d : C_TEXT), 0);
    }
    if (shown(controls)) put_bar(looking ? target : position);
    if (failed || state == PLAY_ENDED || state == PLAY_WAITING || looking || sheet) {
        if (!shown(controls) && !shown(bubble)) show_controls(1);
        touched = lv_tick_get();
    } else if (state == PLAY_PAUSED) touched = lv_tick_get();
    else if (shown(controls) && lv_tick_elaps(touched) > HIDE_MS) show_controls(0);
}

/* ---- jumps ---- */
static void go_to(int ms)
{
    int all = length();
    if (all > 0 && ms > all - 1000) ms = all - 1000;
    if (ms < 0) ms = 0;
    jump = 0;
    host->seek(ms);
    position = ms;
    touched = lv_tick_get();
    show_state();
}

/* Several quick ones become one jump: each would begin to load anew. */
static void add_jump(int side, int with_bubble)
{
    char text[24];
    if (state == PLAY_FAILED || length() <= 0) return;
    if (side != jump_side) { if (jump) go_to(position); }
    jump_side = side; jump += side * 10000; jump_at = lv_tick_get();
    stay = 1;
    if (with_bubble) {
        lv_snprintf(text, sizeof text, TR("%s%d с", "%s%d s"), side < 0 ? "-" : "+", (jump < 0 ? -jump : jump) / 1000);
        set_text(bubble_icon, side < 0 ? IC_BACK_10 : IC_ON_10); set_text(bubble_text, text);
        lv_obj_align(bubble, side < 0 ? LV_ALIGN_LEFT_MID : LV_ALIGN_RIGHT_MID, side < 0 ? 110 : -110, 0);
        lv_obj_set_hidden(bubble, false);
    }
    show_state();
}

static void ten_clicked(lv_event_t *e) { touched = lv_tick_get(); add_jump((int)(intptr_t)lv_event_get_user_data(e), 0); }

/* ---- the finger on the video ---- */
static void finger(lv_event_t *e)
{
    lv_point_t p;
    lv_event_code_t what = lv_event_get_code(e);
    lv_indev_get_point(lv_indev_active(), &p);
    int dx = p.x - from_x, dy = p.y - from_y, all = length();
    if (what == LV_EVENT_PRESSED) { from_x = p.x; from_y = p.y; from_ms = position; moved = 0; was_shown = shown(controls); return; }
    if (what == LV_EVENT_PRESSING) {
        if (!moved && LV_ABS(dx) > 36 && LV_ABS(dx) > 2 * LV_ABS(dy) && all > 0 && state != PLAY_FAILED) { moved = 1; target = from_ms; set_looking(1); from_x = p.x; dx = 0; }
        if (!moved && dy > 110 && dy > 2 * LV_ABS(dx)) { moved = 2; set_size(1); lv_indev_wait_release(lv_indev_active()); return; }
        if (moved == 1) {
            int span = all / 4 < 60000 ? 60000 : all / 4 > 600000 ? 600000 : all / 4;           /* the width of the screen */
            int to = from_ms + (int)((int64_t)dx * span / W);
            to = to < 0 ? 0 : to > all ? all : to;
            if (to != target) { target = to; put_bar(target); }
        }
        return;
    }
    if (moved == 1) { set_looking(0); if (what == LV_EVENT_RELEASED) { stay = 1; go_to(target); } moved = 3; return; }
    if (what != LV_EVENT_RELEASED || moved) return;
    /* a tap */
    int side = p.x < W * 3 / 10 ? -1 : p.x > W * 7 / 10 ? 1 : 0;
    int more = side && ((shown(bubble) && side == jump_side) || (tap_side == side && lv_tick_elaps(tap_at) < TWICE_MS));
    tap_side = side; tap_at = lv_tick_get();
    if (more) { show_controls(0); add_jump(side, 1); return; }
    stay = 1;
    show_controls(!was_shown);
    show_state();
}

static void on_bar(lv_event_t *e)
{
    lv_point_t p;
    lv_event_code_t what = lv_event_get_code(e);
    int all = length();
    lv_indev_get_point(lv_indev_active(), &p);
    if (all <= 0 || state == PLAY_FAILED) return;
    if (what == LV_EVENT_PRESSED || what == LV_EVENT_PRESSING) {
        int x = p.x < BAR_X ? 0 : p.x > BAR_X + BAR_W ? BAR_W : p.x - BAR_X, to = (int)((int64_t)x * all / BAR_W);
        if (looking && to == target) return;
        target = to;
        if (!looking) set_looking(1); else put_bar(target);
    } else if (looking) { set_looking(0); if (what == LV_EVENT_RELEASED) { stay = 1; go_to(target); } }
}

/* ---- buttons ---- */
static void pause_clicked(lv_event_t *e)
{
    (void)e;
    stay = 1;
    if (state == PLAY_FAILED) { player_open(playing, NULL, 0); return; }
    host->pause(state == PLAY_RUNNING || state == PLAY_WAITING || state == PLAY_LOADING);
    touched = lv_tick_get();
    data_changed();
    show_state();
}

static void step_clicked(lv_event_t *e)
{
    int v = next_one((int)(intptr_t)lv_event_get_user_data(e));
    touched = lv_tick_get();
    if (v >= 0) player_open(v, NULL, 0);
}

static void star_clicked(lv_event_t *e) { (void)e; video[playing].star ^= 1; data_changed(); show_state(); page_again(); }
static void small_clicked(lv_event_t *e) { (void)e; set_size(1); show_state(); data_changed(); }
static void channel_clicked(lv_event_t *e) { int v = playing; small_clicked(e); channel_open(v); }
static void mini_clicked(lv_event_t *e) { (void)e; set_size(0); show_controls(1); show_state(); }
static void again_clicked(lv_event_t *e) { (void)e; player_open(playing, NULL, 0); }

static void close_clicked(lv_event_t *e)
{
    (void)e;
    host->close();
    on = 0;
    set_size(0);
    data_changed();
    page_again();
}

/* ---- the sheet at the right: settings of the player, or what comes next ---- */
static void sheet_close(lv_event_t *e)
{
    (void)e;
    if (sheet) lv_obj_delete_async(sheet);
    sheet = NULL;
    touched = lv_tick_get();
}

static lv_obj_t *sheet_open(const char *title)
{
    if (sheet) lv_obj_delete(sheet);
    stay = 1;
    sheet = box(full, 0, 0, W, H, 0, 0);
    lv_obj_set_style_bg_opa(sheet, LV_OPA_TRANSP, 0);
    on_click(sheet, sheet_close, 0);                            /* beside it: away with it */
    lv_obj_t *s = box(sheet, W - SHEET_W, 0, SHEET_W, H, C_PANEL, 0);
    lv_obj_set_clickable(s, true);
    lv_obj_set_pos(label(s, title, f_title, C_TEXT), 28, 22);
    icon_button(s, IC_CLOSE, i_text, SHEET_W - 88, 0, 80, 80, sheet_close, 0);
    return s;
}

static void settings_clicked(lv_event_t *e);

static void open_again(void)                                    /* from the same place, with what has been changed */
{
    if (on_youtube(playing)) { host->open(video[playing].path, position); waiting_since = lv_tick_get(); }
}

enum { SOUNDS = 40 };

static void quality_picked(lv_event_t *e)
{
    int q = (int)(intptr_t)lv_event_get_user_data(e);
    if (q != host->quality(0)) {
        host->quality(q);
        data_changed();
        open_again();
    }
    sheet_close(NULL);
}

static void sound_picked(lv_event_t *e)                         /* for this video only; the options have what holds for all */
{
    struct ui_sound s[SOUNDS];
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i < host->sounds(s, SOUNDS) && !s[i].on) { host->sound(s[i].code); open_again(); }
    sheet_close(NULL);
}

static void fill_picked(lv_event_t *e) { set.fill = (int)(intptr_t)lv_event_get_user_data(e); data_changed(); sheet_close(NULL); }

static void settings_clicked(lv_event_t *e)
{
    (void)e;
    lv_obj_t *s = sheet_open(TR("Налаштування", "Settings"));
    lv_obj_set_pos(label(s, TR("Якість", "Quality"), f_small, C_DIM), 28, 100);
    for (int i = 0; i < 4; i++) {
        lv_obj_t *p = pill(s, quality_name(qualities[i]), host->quality(0) == qualities[i], quality_picked, qualities[i]);
        lv_obj_set_pos(p, 28 + i % 2 * 218, 134 + i / 2 * 72); lv_obj_set_size(p, 206, 60);
    }
    lv_obj_set_pos(label(s, TR("Екран", "Screen"), f_small, C_DIM), 28, 300);
    const char *const name[] = {TR("Усе відео", "Whole video"), TR("На весь екран", "Fill screen")};
    for (int i = 0; i < 2; i++) {
        lv_obj_t *p = pill(s, name[i], set.fill == i, fill_picked, i);
        lv_obj_set_pos(p, 28 + i * 218, 334); lv_obj_set_size(p, 206, 60);
    }
    lv_obj_set_pos(label(s, TR("Вмикати наступне", "Play the next one"), f_text, C_TEXT), 28, 446);
    switch_on(s, SHEET_W - 28 - 84, 438, &set.autoplay, NULL);
    struct ui_sound all[SOUNDS];
    int n = on_youtube(playing) ? host->sounds(all, SOUNDS) : 0;
    if (!n) return;
    lv_obj_set_scrollable(s, true);
    lv_obj_set_scroll_dir(s, LV_DIR_VER);
    lv_obj_set_style_pad_bottom(s, 28, 0);
    lv_obj_set_pos(label(s, TR("Мова звуку в цьому відео", "Audio language of this video"), f_small, C_DIM), 28, 512);
    for (int i = 0; i < n; i++) {
        lv_obj_t *p = pill(s, all[i].name, all[i].on, sound_picked, i);
        lv_obj_set_pos(p, 28, 546 + i * 68); lv_obj_set_size(p, SHEET_W - 56, 58);
    }
}

static void next_picked(lv_event_t *e) { int v = (int)(intptr_t)lv_event_get_user_data(e); sheet_close(NULL); player_open(v, NULL, 0); }

static void sheet_pictures(void)
{
    for (int i = 0; sheet && i < around_count; i++) {
        if (!sheet_thumb[i] || sheet_picture[i].data) continue;
        const uint32_t *pixels = host->picture(video[around[i]].path);
        if (!pixels) continue;
        picture_of(sheet_picture + i, pixels, UI_PICTURE_W, UI_PICTURE_H);
        lv_obj_t *image = lv_image_create(sheet_thumb[i]);
        lv_image_set_src(image, sheet_picture + i);
        lv_image_set_pivot(image, 0, 0);
        lv_image_set_scale(image, 160 * 256 / UI_PICTURE_W);
        lv_obj_set_style_bg_opa(sheet_thumb[i], LV_OPA_TRANSP, 0);
    }
}

static void list_clicked(lv_event_t *e)
{
    (void)e;
    lv_obj_t *s = sheet_open(TR("Далі", "Up next")), *list = box(s, 0, 80, SHEET_W, H - 80, C_PANEL, 0), *current = NULL;
    lv_obj_set_scrollable(list, true); lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(list, 12, 0);
    memset(sheet_thumb, 0, sizeof sheet_thumb); memset(sheet_picture, 0, sizeof sheet_picture);
    for (int i = 0; i < around_count; i++) {
        int v = around[i];
        lv_obj_t *row = box(list, 0, 0, SHEET_W - 24, 108, v == playing ? C_FIELD : C_PANEL, 12);
        lv_obj_set_style_bg_color(row, rgb(C_PRESS), LV_STATE_PRESSED);
        on_click(row, next_picked, v);
        sheet_thumb[i] = box(row, 8, 9, 160, 90, video[v].shade, 8);
        lv_obj_set_clickable(sheet_thumb[i], false);
        line(row, video[v].title, f_small, C_TEXT, 182, 8, SHEET_W - 24 - 192, 2);
        line(row, v == playing ? TR("Зараз грає", "Now playing") : video[v].channel, f_small, v == playing ? C_BLUE : C_DIM, 182, 68, SHEET_W - 24 - 192, 1);
        if (v == playing) current = row;
    }
    if (current) { lv_obj_update_layout(list); lv_obj_scroll_to_view(current, LV_ANIM_OFF); }
    sheet_pictures();
}

void player_language(void)
{
    if (sheet) sheet_close(NULL);
    lv_label_set_text(lv_obj_get_child(again, 0), TR("Спробувати ще раз", "Try again"));
}

/* ---- start ---- */
void player_open(int v, const int *list, int count)
{
    if (v < 0) return;
    if (list) {                                                 /* of a long list only what is near */
        int at = 0;
        while (at < count - 1 && list[at] != v) at++;
        at = at < AROUND / 2 || count <= AROUND ? 0 : at > count - AROUND / 2 ? count - AROUND : at - AROUND / 2;
        around_count = count < AROUND ? count : AROUND;
        memcpy(around, list + at, around_count * sizeof *around);
    }
    int keep = on && small && !list, same = v == playing && on;
    int at = video[v].at, all = video[v].seconds;
    if (!same && (!set.resume || at < 10 || (all > 0 && at > all - 20))) at = 0;
    if (sheet) sheet_close(NULL);
    data_seen(v);
    on = 1; playing = v; position = at * 1000; jump = ended_at = looking = stay = 0; state = PLAY_LOADING;
    video[v].at = at;
    waiting_since = lv_tick_get(); opening = 1; poster_picture.data = NULL;
    char name[120];
    lv_snprintf(name, sizeof name, on_youtube(v) && *video[v].channel ? "%s  ›" : "%s", video[v].channel);
    set_text(title_label, video[v].title); set_text(about_label, name); lv_obj_set_clickable(to_channel, on_youtube(v));
    set_text(mini_title, video[v].title);
    lv_obj_set_hidden(bubble, true); lv_obj_set_hidden(scene, true); lv_obj_set_hidden(middle, false); lv_obj_set_hidden(time_label, false);
    if (!same) host->sound(languages[set.language]);
    host->open(video[v].path, position);
    set_size(keep);
    show_controls(1);
    show_state();
}

void player_tick(lv_timer_t *t)
{
    static uint32_t kept;
    (void)t;
    if (!on) return;
    if (jump && lv_tick_elaps(jump_at) > JUMP_MS) { lv_obj_set_hidden(bubble, true); go_to(position); }
    else if (looking) put_bar(target);                          /* a picture may have come */
    show_state();
    if (sheet) sheet_pictures();
    if (state == PLAY_RUNNING && lv_tick_elaps(kept) > 20000) { kept = lv_tick_get(); data_changed(); }     /* the place, now and then */
}

static lv_obj_t *round_button(lv_obj_t *parent, const char *icon, const lv_font_t *font, int x, int size, lv_event_cb_t cb, intptr_t arg)
{
    lv_obj_t *b = icon_button(parent, icon, font, x - size / 2, 75 - size / 2, size, size, cb, arg);
    lv_obj_set_style_radius(b, size / 2, 0);
    lv_obj_set_style_bg_color(b, rgb(0), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_40, 0);
    return b;
}

static lv_obj_t *shade(int y, int h, int up)                    /* dark at the edge of the screen */
{
    lv_obj_t *s = box(controls, 0, y, W, h, 0, 0);
    lv_obj_set_clickable(s, false);
    lv_obj_set_style_bg_grad_color(s, rgb(0), 0);
    lv_obj_set_style_bg_grad_dir(s, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_bg_main_opa(s, up ? LV_OPA_80 : LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_grad_opa(s, up ? LV_OPA_TRANSP : LV_OPA_80, 0);
    return s;
}

static lv_obj_t *part(lv_obj_t *parent, uint32_t color, lv_opa_t opa)           /* of the bar */
{
    lv_obj_t *o = box(parent, 0, 0, 1, 1, color, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(o, opa, 0);
    lv_obj_set_clickable(o, false);
    return o;
}

void player_create(void)
{
    lv_obj_t *screen = lv_screen_active();
    full = box(screen, 0, 0, W, H, 0, 0);
    lv_obj_set_style_bg_opa(full, LV_OPA_TRANSP, 0);
    lv_obj_set_clickable(full, true);
    static const lv_event_code_t codes[] = {LV_EVENT_PRESSED, LV_EVENT_PRESSING, LV_EVENT_RELEASED, LV_EVENT_PRESS_LOST};
    for (int i = 0; i < 4; i++) lv_obj_add_event_cb(full, finger, codes[i], NULL);

    poster = lv_image_create(full);
    lv_obj_center(poster);
    lv_image_set_scale(poster, H * 256 / UI_PICTURE_H + 1);
    lv_obj_set_style_image_opa(poster, LV_OPA_50, 0);
    lv_obj_set_hidden(poster, true);

    controls = box(full, 0, 0, W, H, 0, 0);
    lv_obj_set_style_bg_opa(controls, LV_OPA_30, 0);
    lv_obj_set_clickable(controls, false);
    shade(0, 150, 1); shade(H - 220, 220, 0);
    icon_button(controls, IC_DOWN, i_big, 12, 8, 88, 88, small_clicked, 0);
    title_label = line(controls, "", f_title, C_TEXT, 116, 16, 780, 1);
    to_channel = box(controls, 104, 52, 640, 42, C_PRESS, 10);  /* the name of the channel leads to its page */
    lv_obj_set_style_bg_opa(to_channel, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(to_channel, LV_OPA_COVER, LV_STATE_PRESSED);
    on_click(to_channel, channel_clicked, 0);
    about_label = line(controls, "", f_small, C_DIM, 116, 58, 780, 1);
    icon_button(controls, IC_LIST, i_text, W - 292, 8, 88, 88, list_clicked, 0);
    star_icon = lv_obj_get_child(icon_button(controls, IC_STAR_OFF, i_text, W - 196, 8, 88, 88, star_clicked, 0), 0);
    icon_button(controls, IC_SETTINGS, i_text, W - 100, 8, 88, 88, settings_clicked, 0);

    middle = box(controls, 200, 230, W - 400, 150, 0, 0);
    lv_obj_set_style_bg_opa(middle, LV_OPA_TRANSP, 0);
    lv_obj_set_clickable(middle, false);
    round_button(middle, IC_PREV, i_text, 90, 88, step_clicked, -1);
    round_button(middle, IC_BACK_10, i_big, 250, 100, ten_clicked, -1);
    play_icon = lv_obj_get_child(round_button(middle, IC_PAUSE, i_huge, 440, 132, pause_clicked, 0), 0);
    round_button(middle, IC_ON_10, i_big, 630, 100, ten_clicked, 1);
    round_button(middle, IC_NEXT, i_text, 790, 88, step_clicked, 1);
    status = line(controls, "", f_text, C_TEXT, 140, 400, W - 280, 1);
    lv_obj_set_style_text_align(status, LV_TEXT_ALIGN_CENTER, 0);
    again = pill(controls, TR("Спробувати ще раз", "Try again"), 1, again_clicked, 0);
    lv_obj_set_size(again, 290, 64);
    lv_obj_align(again, LV_ALIGN_CENTER, 0, -24);

    time_label = label(controls, "", f_text, C_TEXT);
    lv_obj_set_pos(time_label, BAR_X, 502);
    track = part(controls, 0xffffff, LV_OPA_30); loaded = part(controls, 0xffffff, LV_OPA_40);
    played = part(controls, C_RED, LV_OPA_COVER); knob = part(controls, C_RED, LV_OPA_COVER);
    lv_obj_t *hit = box(controls, 0, BAR_Y - 34, W, H - BAR_Y + 34, 0, 0);
    lv_obj_set_style_bg_opa(hit, LV_OPA_TRANSP, 0);
    lv_obj_set_clickable(hit, true);
    lv_obj_set_press_lock(hit, true);                           /* the finger may leave the bar while it looks for a place */
    for (int i = 0; i < 4; i++) lv_obj_add_event_cb(hit, on_bar, codes[i], NULL);

    scene = box(full, 0, 0, UI_SCENE_W + 6, 50, 0x000000, 12);
    lv_obj_set_style_bg_opa(scene, LV_OPA_80, 0);
    lv_obj_set_clickable(scene, false);
    scene_image = lv_image_create(scene);
    lv_obj_set_pos(scene_image, 3, 3);
    scene_time = label(scene, "", f_title, C_TEXT);

    wait_sign = lv_spinner_create(full);
    lv_obj_remove_style_all(wait_sign);
    lv_obj_set_clickable(wait_sign, false);
    lv_obj_set_size(wait_sign, 92, 92);
    lv_obj_set_pos(wait_sign, W / 2 - 46, 305 - 46);
    lv_obj_set_style_arc_width(wait_sign, 7, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(wait_sign, rgb(0xffffff), LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(wait_sign, true, LV_PART_INDICATOR);
    lv_spinner_set_anim_params(wait_sign, 1100, 270);

    bubble = box(full, 0, 0, 170, 170, 0, 85);
    lv_obj_set_style_bg_opa(bubble, LV_OPA_60, 0);
    lv_obj_set_clickable(bubble, false);
    bubble_icon = label(bubble, IC_ON_10, i_big, C_TEXT); lv_obj_align(bubble_icon, LV_ALIGN_CENTER, 0, -22);
    bubble_text = label(bubble, "", f_text, C_TEXT);
    lv_obj_set_width(bubble_text, 170); lv_obj_set_style_text_align(bubble_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(bubble_text, LV_ALIGN_CENTER, 0, 34);
    lv_obj_set_hidden(bubble, true); lv_obj_set_hidden(scene, true); lv_obj_set_hidden(wait_sign, true);

    mini = box(screen, RAIL, H - MINI, PAGE_W, MINI, C_FIELD, 0);
    lv_obj_set_style_bg_color(mini, rgb(C_PRESS), LV_STATE_PRESSED);
    on_click(mini, mini_clicked, 0);
    int x = (MINI - 4) * 16 / 9;
    lv_obj_t *hole = box(mini, 0, 4, x, MINI - 4, 0, 0);
    lv_obj_set_clickable(hole, false);
    mini_poster = lv_image_create(hole);
    lv_obj_center(mini_poster);
    lv_image_set_scale(mini_poster, (MINI - 4) * 256 / UI_PICTURE_H + 1);
    lv_obj_set_hidden(mini_poster, true);
    lv_obj_t *rest = box(mini, 0, 0, PAGE_W, 4, C_FAINT, 0);
    lv_obj_set_clickable(rest, false);
    mini_bar = box(mini, 0, 0, 0, 4, C_RED, 0);
    lv_obj_set_clickable(mini_bar, false);
    mini_title = line(mini, "", f_text, C_TEXT, x + 20, 17, PAGE_W - x - 20 - 220, 1);
    mini_about = line(mini, "", f_small, C_DIM, x + 20, 50, PAGE_W - x - 20 - 220, 1);
    mini_icon = lv_obj_get_child(icon_button(mini, IC_PAUSE, i_big, PAGE_W - 200, 6, 96, MINI - 8, pause_clicked, 0), 0);
    icon_button(mini, IC_CLOSE, i_text, PAGE_W - 104, 6, 96, MINI - 8, close_clicked, 0);
    set_size(0);
}
