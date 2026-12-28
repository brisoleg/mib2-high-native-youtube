#ifndef MIBTUBE_STDIO_H
#define MIBTUBE_STDIO_H
#include <stdarg.h>
#include <stddef.h>
typedef struct mibtube_file FILE;
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define EOF (-1)
int snprintf(char *, size_t, const char *, ...), vsnprintf(char *, size_t, const char *, va_list);
/* FFmpeg only prints to stderr in places that are never reached here. */
#define stderr ((FILE *)0)
#define stdout ((FILE *)0)
#define fprintf(...) ((void)0)
#define printf(...) ((void)0)
#define fputs(...) ((void)0)
#define fflush(...) ((void)0)
#define perror(...) ((void)0)
#define _IONBF 0x400
FILE *fdopen(int, const char *), *fopen(const char *, const char *);
int setvbuf(FILE *, char *, int, size_t), fclose(FILE *);
size_t fread(void *, size_t, size_t, FILE *);
int sscanf(const char *, const char *, ...);
#endif
