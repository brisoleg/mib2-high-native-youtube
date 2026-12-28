/*
 * For stress-test on the unit: takes the place of the C library's malloc for the program and for libcurl and OpenSSL
 * too. Memory is never used twice; every block has a mark in front and behind and is looked at again after its end.
 * Prints who had asked for a block that was damaged. Addresses inside the program: look them up in stress-heap.sym.
 */
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

extern void *mmap(void *, size_t, int, int, int, long);
extern void _exit(int);
extern void *dlsym(void *, const char *);
struct info { const char *file; void *base; const char *name; void *at; };
enum { PROT = 0x300, MAP = 0x80082, SMALL = 256 << 20, LARGE = 700 << 20, MARK = 0x5afe0b10, FILL = 1 << 20, TAIL = 16 };
struct block { uint32_t mark, size, by, freed; uint32_t pad[11], end; };         /* 64 bytes; the data follows */
static struct area { uint8_t *base; size_t used, checked, room; } area[2];       /* small blocks, large blocks */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int reports;

static void where(const char *what, uint32_t pc)
{
    static int (*look)(void *, struct info *);
    struct info i = {0, 0, 0, 0};
    char line[256];
    if (!look) look = dlsym((void *)-2, "dladdr");
    if (look) look((void *)(uintptr_t)pc, &i);
    int n = snprintf(line, sizeof line, "HEAP:   %s %08x %s+%x %s\n", what, pc, i.file ? i.file : "?", pc - (uint32_t)(uintptr_t)i.base, i.name ? i.name : "");
    n = write(1, line, n); (void)n;
}

static void bad(const char *what, struct block *b, int at, uint32_t by)
{
    char line[200];
    const uint8_t *p = (uint8_t *)(b + 1) + at;
    if (reports++ > 12) return;
    int n = snprintf(line, sizeof line, "HEAP: %s: block %p of %u bytes, at byte %d: %02x%02x%02x%02x %02x%02x%02x%02x\n", what, (void *)(b + 1), b->size, at,
                     p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7]);
    n = write(1, line, n); (void)n;
    where("asked for by", b->by); if (b->freed) where("given back by", b->freed); where("seen by", by);
}

static size_t whole(uint32_t size) { return (sizeof(struct block) + size + TAIL + 63) & ~63u; }

static void look_at(struct block *b, uint32_t by)
{
    const uint8_t *p = (uint8_t *)(b + 1);
    for (int i = 0; i < 11; i++) if (b->pad[i]) { bad("written in front", b, (i - 12) * 4, by); memset(b->pad, 0, sizeof b->pad); break; }
    for (int i = 0; i < TAIL; i++) if (p[b->size + i] != 0xa5) { bad("written behind the end", b, b->size + i, by); memset((void *)(p + b->size), 0xa5, TAIL); break; }
    if (b->freed) for (uint32_t i = 0, n = b->size < FILL ? b->size : FILL; i < n; i++)
        if (p[i] != 0xdb) { bad("written after its end", b, i, by); memset((void *)p, 0xdb, n); break; }
}

void heap_check(void)                                   /* walks everything */
{
    pthread_mutex_lock(&lock);
    for (int k = 0; k < 2; k++) for (size_t at = 0; at < area[k].used;) {
        struct block *b = (struct block *)(area[k].base + at);
        if (b->mark != MARK || b->end != MARK) { bad("its mark is gone", b, -64, 0); break; }
        look_at(b, 0);
        at += whole(b->size);
    }
    pthread_mutex_unlock(&lock);
}

static void *get(size_t size, size_t align, uint32_t by)
{
    pthread_mutex_lock(&lock);
    struct area *a = area + (size >= 65536);
    if (!a->base) { a->room = a == area ? SMALL : LARGE; a->base = mmap(0, a->room, PROT, MAP, -1, 0); if ((intptr_t)a->base == -1) _exit(99); }
    if (align > 64) _exit(97);                          /* nobody asks for more */
    struct block *b = (struct block *)(a->base + a->used);
    if (a->used + whole(size) > a->room) { pthread_mutex_unlock(&lock); int n = write(1, "HEAP: full\n", 11); (void)n; _exit(98); }
    a->used += whole(size);
    *b = (struct block){MARK, size, by, 0, {0}, MARK};
    memset((uint8_t *)(b + 1) + size, 0xa5, TAIL);
    pthread_mutex_unlock(&lock);
    return b + 1;
}

static int ours(const void *p) { for (int k = 0; k < 2; k++) if ((uint8_t *)p >= area[k].base && (uint8_t *)p < area[k].base + area[k].used) return 1; return 0; }
#define BY ((uint32_t)(uintptr_t)__builtin_return_address(0))

void *malloc(size_t n) { void *p = get(n, 0, BY); memset(p, 0xcd, n < 65536 ? n : 0); return p; }
void *calloc(size_t n, size_t m) { void *p = get(n * m, 0, BY); memset(p, 0, n * m); return p; }
void *memalign(size_t a, size_t n) { return get(n, a, BY); }
int posix_memalign(void **p, size_t a, size_t n) { *p = get(n, a, BY); return 0; }
static void drop(void *p, uint32_t by)
{
    if (!p) return;
    if (!ours(p)) { static void (*theirs)(void *); if (!theirs) theirs = dlsym((void *)-3, "free"); (void)theirs; where("a block that is not ours, left alone; by", by); return; }
    struct block *b = (struct block *)p - 1;
    pthread_mutex_lock(&lock);
    if (b->mark != MARK || b->end != MARK) bad("its mark is gone", b, -64, by);
    else if (b->freed) bad("given back twice", b, 0, by);
    else { look_at(b, by); memset(p, 0xdb, b->size < FILL ? b->size : FILL); b->freed = by; }
    pthread_mutex_unlock(&lock);
}
void free(void *p) { drop(p, BY); }
void *realloc(void *p, size_t n)
{
    void *q = get(n, 0, BY);
    if (p) { struct block *b = (struct block *)p - 1; memcpy(q, p, b->size < n ? b->size : n); drop(p, BY); }
    return q;
}
