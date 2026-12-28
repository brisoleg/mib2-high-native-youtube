#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "priority.h"
#include "store.h"
#ifdef __arm__
int fsync(int), rename(const char *, const char *), mkdir(const char *, unsigned);
#else
#include <sys/stat.h>
#endif
#define LOG(...) do { char l_[200]; int n_ = snprintf(l_, sizeof l_, "mibtube: " __VA_ARGS__); \
                      n_ = write(1, l_, n_ < (int)sizeof l_ ? n_ : (int)sizeof l_ - 1); (void)n_; } while (0)

static char file[256];
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t work = PTHREAD_COND_INITIALIZER;
static char *waiting;                           /* the newest text that is not written yet */
static int writing;

int store_write(const char *file, const char *text, int mode)
{
    char beside[260];
    if (strlen(file) > sizeof beside - 5) return -1;
    snprintf(beside, sizeof beside, "%s.new", file);
    size_t left = strlen(text);
    int fd = open(beside, O_WRONLY | O_CREAT | O_TRUNC, mode), n = 0;
    if (fd < 0) return -1;
    while (left && (n = write(fd, text, left)) > 0) { text += n; left -= n; }
    int bad = left || fsync(fd);
    if (close(fd)) bad = 1;
    return bad ? -1 : rename(beside, file);
}

static void *writer(void *arg)
{
    (void)arg;
    run_at(IN_BACKGROUND);
    pthread_mutex_lock(&lock);
    for (;;) {
        while (!waiting) pthread_cond_wait(&work, &lock);
        char *text = waiting;
        waiting = 0; writing = 1;
        pthread_mutex_unlock(&lock);
        if (store_write(file, text, 0644)) LOG("store: cannot write %s\n", file);
        free(text);
        pthread_mutex_lock(&lock);
        writing = 0;
    }
    return 0;
}

void store_init(const char *folder)
{
    pthread_t t;
    pthread_attr_t a;
    if (!folder || strlen(folder) > 200) return;
    mkdir(folder, 0755);
    pthread_attr_init(&a); pthread_attr_setstacksize(&a, 128 * 1024);
    if (!pthread_create(&t, &a, writer, 0)) {
        snprintf(file, sizeof file, "%s/library.txt", folder);
    }
    pthread_attr_destroy(&a);
}

int store_load(char *to, int size)
{
    int fd = file[0] ? open(file, O_RDONLY) : -1, n, all = 0;
    if (fd < 0) return -1;
    while (all < size && (n = read(fd, to + all, size - all)) > 0) all += n;
    close(fd);
    LOG("store: %d bytes\n", all);
    return all;
}

void store_save(const char *text)
{
    char *mine = file[0] ? malloc(strlen(text) + 1) : 0;
    if (!mine) return;
    strcpy(mine, text);
    pthread_mutex_lock(&lock);
    free(waiting);
    waiting = mine;
    pthread_cond_signal(&work);
    pthread_mutex_unlock(&lock);
}

void store_finish(void)
{
    for (int i = 0; i < 300; i++) {
        pthread_mutex_lock(&lock);
        int busy = waiting || writing;
        pthread_mutex_unlock(&lock);
        if (!busy) return;
        usleep(10000);
    }
    LOG("store: still writing\n");
}
