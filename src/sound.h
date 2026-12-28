/* 48 kHz stereo to the unit's audio driver. The driver takes samples only while the HMI has set a route for us. */
#ifndef MIBTUBE_SOUND_H
#define MIBTUBE_SOUND_H
#include <stdint.h>
enum { SOUND_RATE = 48000, SOUND_BLOCK = 512, SOUND_BLOCKS = 3 };       /* MPL3: 3 buffers of 512 samples */
enum { SOUND_OK, SOUND_NO_ROUTE, SOUND_FAILED };
int sound_open(void);                                   /* 0 when the device is there */
int sound_write(const int16_t samples[SOUND_BLOCK * 2]);/* waits for a free buffer */
void sound_close(void);
#endif
