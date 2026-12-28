/* The few firmware functions the program uses; no QNX SDK headers needed. */
#ifndef MIBTUBE_QNX_H
#define MIBTUBE_QNX_H
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include <stdint.h>
typedef uint32_t u32;
struct qnx_time { u32 sec; int nsec; };
extern void *dlopen(const char *, int), *dlsym(void *, const char *);
extern char *dlerror(void);
extern int snprintf(char *, size_t, const char *, ...), write(int, const void *, size_t), read(int, void *, size_t);
extern int open(const char *, int, ...), access(const char *, int), usleep(u32), close(int), fcntl(int, int, ...), kill(int, int);
extern int spawnle(int, const char *, const char *, ...), clock_gettime(int, struct qnx_time *);
extern u32 strftime(char *, size_t, const char *, const void *), time(u32 *);
extern void *localtime(const u32 *);
extern void _exit(int);
#define LOG(...) do { char l_[200]; int n_ = snprintf(l_, sizeof l_, "mibtube: " __VA_ARGS__); \
                      write(1, l_, n_ < (int)sizeof l_ ? n_ : (int)sizeof l_ - 1); } while (0)
#endif
