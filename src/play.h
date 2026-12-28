/* Playback rules between the screens, the player core and the HMI's sound: nothing plays unless we are heard. */
#ifndef MIBTUBE_PLAY_H
#define MIBTUBE_PLAY_H
#include "ui.h"
void play_init(int answers, int requests);      /* pipes to the HMI (hmi/src/Sound.java); -1: started without it */
void play_poll(void);
void play_open(const char *path, int ms);       /* from this place */
void play_close(void);
void play_pause(int paused);
void play_seek(int ms);
enum ui_play play_state(int *ms);
#endif
