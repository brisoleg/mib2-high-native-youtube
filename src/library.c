/*
 * Finds *.mp4 in the folder mibtube/videos of the unit's SD cards and USB sticks, and the addresses in
 * mibtube/links.txt there: one per line, "https://.../video.mp4 | Title"; # starts a remark.
 */
#include "qnx.h"
#include "library.h"
#include "media.h"
#include "net.h"
#include "ui.h"

enum { FILES = 24, LINKS = 24 };
struct entry { char room[16]; short length, name_length; char name[1]; };       /* QNX 6.5 struct dirent */
extern void *opendir(const char *);
extern struct entry *readdir(void *);
extern int closedir(void *);

static int is_mp4(const char *name)
{
    size_t n = strlen(name);
    const char *e = name + n - 4;
    return n > 4 && name[0] != '.' && e[0] == '.' && (e[1] | 32) == 'm' && (e[2] | 32) == 'p' && e[3] == '4';
}

static int by_name(const void *a, const void *b) { return strcmp(a, b); }

static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t') s++;
    size_t n = strlen(s);
    while (n && (unsigned char)s[n - 1] <= ' ') s[--n] = 0;
    return s;
}

static void links(const char *folder)
{
    static char text[16384];
    int n = 0, got = 0, count = 0;
    snprintf(text, sizeof text, "%.*s/links.txt", (int)(strlen(folder) - strlen("/videos")), folder);
    int fd = open(text, 0);
    if (fd < 0) return;
    while (got < (int)sizeof text - 1 && (n = read(fd, text + got, sizeof text - 1 - got)) > 0) got += n;
    close(fd);
    text[got] = 0;
    for (char *line = text, *next; line && count < LINKS; line = next) {
        if ((next = strchr(line, '\n'))) *next++ = 0;
        char *title = strchr(line, '|');
        if (title) *title++ = 0;
        line = trim(line);
        if (!net_is_url(line)) continue;
        title = title ? trim(title) : "";
        ui_add_video(line, *title ? title : line, "Online", "", "", 0);
        count++;
    }
    LOG("links.txt beside %s: %d addresses\n", folder, count);
}

void library_scan(void)
{
    static const struct { const char *folder, *about; } place[] = {
        {"/fs/sda0/mibtube/videos", "SD 1"}, {"/fs/sdb0/mibtube/videos", "SD 2"},
        {"/fs/usb0_0/mibtube/videos", "USB"}, {"/fs/usb1_0/mibtube/videos", "USB"}};
    static char name[FILES][128];
    for (unsigned p = 0; p < sizeof place / sizeof *place; p++) {
        links(place[p].folder);
        void *dir = opendir(place[p].folder);
        if (!dir) continue;
        int n = 0;
        for (struct entry *e; n < FILES && (e = readdir(dir));)
            if (is_mp4(e->name) && strlen(e->name) < sizeof *name) strcpy(name[n++], e->name);
        closedir(dir);
        qsort(name, n, sizeof *name, by_name);
        for (int i = 0; i < n; i++) {
            char path[200];
            struct media_info info;
            snprintf(path, sizeof path, "%s/%s", place[p].folder, name[i]);
            if (media_probe(path, &info)) { LOG("not playable: %s\n", path); continue; }
            name[i][strlen(name[i]) - 4] = 0;
            ui_add_video(path, info.title[0] ? info.title : name[i], place[p].about, "", "", info.seconds);
        }
        LOG("%s: %d files\n", place[p].folder, n);
    }
}
