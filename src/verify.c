/*
 * "mibtube verify LIST": the unit has no cksum or cmp, so the installer checks its copies with this.
 * LIST has lines "CRC32 SIZE NAME" (hexadecimal, decimal, file beside the list), made by tools/make-release.sh.
 */
#include "qnx.h"
#include "verify.h"

static u32 table[256];

static int whole(const char *path, u32 crc, u32 size)
{
    static unsigned char part[65536];
    u32 c = ~0u, total = 0;
    int n, fd = open(path, 0);
    if (fd < 0) { LOG("verify: %s is missing\n", path); return 0; }
    while ((n = read(fd, part, sizeof part)) > 0) {
        for (int i = 0; i < n; i++) c = table[(c ^ part[i]) & 255] ^ c >> 8;
        total += (u32)n;
    }
    close(fd);
    if (!n && total == size && ~c == crc) return 1;
    LOG("verify: %s is damaged: %u bytes, %08x\n", path, total, ~c);
    return 0;
}

int verify(const char *list)
{
    static char text[4096], path[300];
    int n, got = 0, good = 0, bad = 0, fd = open(list, 0);
    if (fd < 0) { LOG("verify: no %s\n", list); return 1; }
    while (got < (int)sizeof text - 1 && (n = read(fd, text + got, sizeof text - 1 - (u32)got)) > 0) got += n;
    close(fd);
    for (u32 i = 0; i < 256; i++) {
        u32 c = i;
        for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1;
        table[i] = c;
    }
    const char *slash = strrchr(list, '/');
    int folder = slash ? (int)(slash - list) + 1 : 0;
    for (char *line = text, *next; line && *line; line = next) {
        if ((next = strchr(line, '\n'))) *next++ = 0;
        char *end;
        u32 crc = strtoul(line, &end, 16), size = strtoul(end, &end, 10);
        if (*end != ' ' || !end[1]) { bad++; continue; }
        snprintf(path, sizeof path, "%.*s%s", folder, list, end + 1);
        if (whole(path, crc, size)) good++; else bad++;
    }
    LOG("verify: %d good, %d bad\n", good, bad);
    return !good || bad;
}
