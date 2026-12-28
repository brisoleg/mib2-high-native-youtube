/* Plays one MP4 (H.264 + AAC), local or from an http(s) address; or two, the picture and the sound: "ADDRESS ADDRESS". Decodes on its own threads; the picture is taken by the drawing thread. */
#ifndef MIBTUBE_MEDIA_H
#define MIBTUBE_MEDIA_H
#include <stdint.h>
enum media_state { MEDIA_NONE, MEDIA_OPENING, MEDIA_READY, MEDIA_ENDED, MEDIA_FAILED };
enum { MEDIA_SPARE = 256 };     /* bytes behind a picture: on ARM swscale writes 16 pixels at a time, also when the width is 854 */
struct media_info { char title[96]; int seconds, width, height, sound; };

int media_probe(const char *path, struct media_info *info);     /* 0 when the file can be played */
void media_open(const char *path, int start_ms);                /* returns at once; starts paused */
/* Turns a path that is no file (it does not begin with /) into addresses. On the reading thread, may take its time. */
extern int (*media_resolve)(const char *path, char *addresses, int size, const volatile int *stop);
void media_close(void);
void media_pause(int paused);
void media_seek(int ms);
enum media_state media_state(void);
int media_position(void), media_length(void);                   /* ms; length 0: not known (yet) */
int media_loading(void);                                        /* waiting for the network, or for the picture after a seek */
int media_loaded(void);                                         /* ms: loaded up to here; 0: not known */
/* The picture that is due in lead ms (the time it takes to get it on the screen), or NULL when the one shown last is
 * still right. Valid until the next call. */
const uint8_t *media_picture(int lead, int *width, int *height);        /* B, G, R, X; no gaps between lines */
void media_report(void);                                        /* writes counters to the log */
#endif
