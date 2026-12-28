/* Just enough declarations to build LVGL and FFmpeg without the QNX SDK; the firmware's libc does the work. */
#ifndef MIBTUBE_STDLIB_H
#define MIBTUBE_STDLIB_H
#include <stddef.h>
void *malloc(size_t), *realloc(void *, size_t), *calloc(size_t, size_t);
void free(void *), abort(void) __attribute__((noreturn)), exit(int) __attribute__((noreturn));
void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
void *bsearch(const void *, const void *, size_t, size_t, int (*)(const void *, const void *));
int atoi(const char *), abs(int);
static inline long labs(long v) { return v < 0 ? -v : v; }
long strtol(const char *, char **, int);
unsigned long strtoul(const char *, char **, int);
long long strtoll(const char *, char **, int), llabs(long long);
unsigned long long strtoull(const char *, char **, int);
double strtod(const char *, char **), atof(const char *);
int posix_memalign(void **, size_t, size_t), mkstemp(char *);
char *getenv(const char *);
#endif
