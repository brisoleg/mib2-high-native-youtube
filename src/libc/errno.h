/* QNX 6.5 numbers. */
#ifndef MIBTUBE_ERRNO_H
#define MIBTUBE_ERRNO_H
extern int *__get_errno_ptr(void);
#define errno (*__get_errno_ptr())
#define EPERM 1
#define ENOENT 2
#define EINTR 4
#define EIO 5
#define EBADF 9
#define EAGAIN 11
#define ENOMEM 12
#define EACCES 13
#define EBUSY 16
#define EEXIST 17
#define ENODEV 19
#define EINVAL 22
#define ENOSPC 28
#define EPIPE 32
#define EDOM 33
#define ERANGE 34
#define EILSEQ 88
#define ENOSYS 89
#define ENOTSUP 48
#define ETIMEDOUT 260
#endif
