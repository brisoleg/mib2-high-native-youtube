#ifndef MIBTUBE_SYS_STAT_H
#define MIBTUBE_SYS_STAT_H
#include <sys/types.h>
/* Only so that FFmpeg's unused av_file_map compiles: NOT the layout QNX uses. */
struct stat { off_t st_size; };
int mkdir(const char *, mode_t), fstat(int, struct stat *);
#endif
