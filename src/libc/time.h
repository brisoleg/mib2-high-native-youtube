#ifndef MIBTUBE_TIME_H
#define MIBTUBE_TIME_H
#include <stddef.h>
typedef unsigned time_t;
typedef int clockid_t;
struct timespec { time_t tv_sec; long tv_nsec; };
struct tm { int tm_sec, tm_min, tm_hour, tm_mday, tm_mon, tm_year, tm_wday, tm_yday, tm_isdst; long tm_gmtoff; const char *tm_zone; };
typedef unsigned clock_t;
clock_t clock(void);
#define CLOCKS_PER_SEC 1000000
#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 2
time_t time(time_t *), mktime(struct tm *);
struct tm *gmtime(const time_t *), *localtime(const time_t *);
struct tm *gmtime_r(const time_t *, struct tm *), *localtime_r(const time_t *, struct tm *);
size_t strftime(char *, size_t, const char *, const struct tm *);
int clock_gettime(clockid_t, struct timespec *);
#endif
