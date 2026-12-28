/* One small file that must survive the power going away at any moment: written beside the old one, then renamed. */
#ifndef MIBTUBE_STORE_H
#define MIBTUBE_STORE_H
void store_init(const char *folder);            /* NULL: nothing is kept */
int store_load(char *to, int size);             /* the length, -1: nothing there */
void store_save(const char *text);              /* returns at once; a thread writes it */
int store_write(const char *file, const char *text, int mode);          /* at once, in the same way; 0: done */
void store_finish(void);                        /* waits until it is written, 3 s at most */
#endif
