/*
 * The unit's C library makes a block of 16 bytes for an aligned request of up to 4 bytes. Once free, such a block is too
 * short for the list's links and the size at its end: they overwrite each other, and a later free or memalign stops the
 * program ("Malloc Check Failed", dlist.c:983 or 1171). FFmpeg asks for blocks that small. So: never fewer than 16 bytes.
 * Shown by tools/malloc-test.c: "stab 1 4" stops, "sta 1 4" does not.
 */
#include <errno.h>
#include <stddef.h>
extern void *memalign(size_t, size_t);
int posix_memalign(void **to, size_t align, size_t size)
{
    void *p = memalign(align, size < 16 ? 16 : size);
    if (!p) return ENOMEM;
    *to = p;
    return 0;
}
