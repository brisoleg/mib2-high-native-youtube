/* YouTube without a browser: search, pictures, and the addresses of a video's streams. A video's path is "yt:" and its id. */
#ifndef MIBTUBE_YOUTUBE_H
#define MIBTUBE_YOUTUBE_H
#include <stdint.h>
#include "ui.h"
int yt_is(const char *path);
void yt_start(void);
void yt_search(const char *words, enum ui_list);        /* returns at once; an older search is forgotten */
void yt_more(const char *next, enum ui_list);           /* the next page of a list; next: from yt_next */
int yt_next(char *to, int size);                        /* after yt_found; the length, 0: there is no more */
int yt_found(struct ui_result *to, int most);           /* once per search the count; UI_SEARCHING, UI_NO_ANSWER */
void yt_channel(struct ui_channel *to);                 /* of the last list of a channel */
const uint32_t *yt_picture(const char *key);            /* path: UI_PICTURE_W x _H; a channel's face: UI_FACE x UI_FACE. NULL: not there yet, ask again */
int yt_scene(const char *path, int ms, uint32_t *to);   /* what is to be seen there, UI_SCENE_W x _H; 0: not known (yet), ask again */
void yt_speak(int english);                              /* the language of the lists and of the reasons */
const char *yt_place(void);                             /* the same as a part of a request: "hl":"uk",... */
int yt_quality(int height);                             /* sets the largest height (0: only asks), + 1: also 60 pictures a second; returns it */
void yt_sound(const char *language);                    /* for the next yt_streams: "uk"; "" or not to be had: the original */
int yt_sounds(struct ui_sound *to, int most);           /* the languages of the last one; 0: only one, or not known */
/* For media.c: "hls:PICTURE hls:SOUND", two playlists. Waits; ends early when *stop is set. 0: done */
int yt_streams(const char *path, char *addresses, int size, const volatile int *stop);
const char *yt_reason(void);                            /* why the last yt_streams failed, in YouTube's words; or "" */
#endif
