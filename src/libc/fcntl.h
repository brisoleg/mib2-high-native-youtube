/* QNX 6.5 values. Files are opened with open64/lseek64: off_t is 64 bits wide here. */
#ifndef MIBTUBE_FCNTL_H
#define MIBTUBE_FCNTL_H
#include <sys/types.h>
#define O_RDONLY 0
#define O_WRONLY 1
#define O_RDWR 2
#define O_NONBLOCK 0200
#define O_CREAT 0400
#define O_TRUNC 01000
#define O_APPEND 010
#define F_SETFD 2
#define FD_CLOEXEC 1
#define F_GETFL 3
#define F_SETFL 4
int open64(const char *, int, ...), fcntl(int, int, ...);
#define open open64
#endif
