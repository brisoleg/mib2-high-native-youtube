#ifndef MIBTUBE_UNISTD_H
#define MIBTUBE_UNISTD_H
#include <sys/types.h>
int read(int, void *, size_t), write(int, const void *, size_t), close(int), access(const char *, int), usleep(unsigned);
int isatty(int), unlink(const char *);
off_t lseek64(int, off_t, int);
#define lseek lseek64
#endif
