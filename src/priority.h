/*
 * The HMI starts us with priority 13, most services of the unit have 10. Decoding takes all the time it can get: at 13
 * it kept them waiting (seen: "flush partition is taking longer than 30000ms"). So the work in the background shares
 * with them, and only the screen and the sound go first. A new thread inherits the priority of the one that starts it.
 */
#ifndef MIBTUBE_PRIORITY_H
#define MIBTUBE_PRIORITY_H
#include <pthread.h>
enum { IN_BACKGROUND = 10, FOR_SOUND = 13 };
#ifdef __arm__
int pthread_setschedprio(pthread_t, int);
static inline void run_at(int priority) { pthread_setschedprio(pthread_self(), priority); }
#else
static inline void run_at(int priority) { (void)priority; }
#endif
#endif
