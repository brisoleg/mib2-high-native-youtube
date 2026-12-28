#include <stdlib.h>
#include <string.h>
#include "json.h"

static const char *space(const char *p) { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++; return p; }

static const char *string_end(const char *p)            /* p at the opening quote */
{
    for (p++; *p != '"'; p++) if (!*p || (*p == '\\' && !*++p)) return 0;
    return p + 1;
}

const char *json_end(const char *p)
{
    int depth = 0;
    if (!p) return 0;
    p = space(p);
    if (*p == '"') return string_end(p);
    if (*p != '{' && *p != '[') {
        const char *begun = p;
        while (*p && !strchr(",]} \t\r\n", *p)) p++;
        return p > begun ? p : 0;
    }
    for (;;) {
        if (!*p) return 0;
        if (*p == '"') { if (!(p = string_end(p))) return 0; continue; }
        if (*p == '{' || *p == '[') depth++;
        else if ((*p == '}' || *p == ']') && !--depth) return p + 1;
        p++;
    }
}

const char *json_first(const char *p)
{
    if (!p || *(p = space(p)) != '[') return 0;
    p = space(p + 1);
    return *p == ']' || !*p ? 0 : p;
}

const char *json_next(const char *item)
{
    const char *p = json_end(item);
    if (!p || *(p = space(p)) != ',') return 0;
    return space(p + 1);
}

static const char *member(const char *p, const char *key, size_t length)
{
    if (*(p = space(p)) != '{') return 0;
    for (p = space(p + 1); *p == '"'; p = space(p + 1)) {
        const char *name = p + 1, *end = string_end(p);
        if (!end || *(p = space(end)) != ':') return 0;
        p = space(p + 1);
        if ((size_t)(end - 1 - name) == length && !memcmp(name, key, length)) return p;
        if (!(p = json_end(p)) || *(p = space(p)) != ',') return 0;
    }
    return 0;
}

const char *json_at(const char *p, const char *path)
{
    while (p && *path) {
        size_t n = strcspn(path, ".");
        if (*path >= '0' && *path <= '9') { p = json_first(p); for (int i = atoi(path); p && i > 0; i--) p = json_next(p); }
        else p = member(p, path, n);
        path += n + (path[n] == '.');
    }
    return p;
}

static int hex(const char *p)
{
    int v = 0;
    for (int i = 0; i < 4; i++) {
        int c = p[i] | 32, d = p[i] >= '0' && p[i] <= '9' ? p[i] - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
        if (d < 0) return -1;
        v = v << 4 | d;
    }
    return v;
}

int json_string(const char *p, char *out, int size)
{
    int n = 0;
    if (size > 0) out[0] = 0;
    if (!p || *(p = space(p)) != '"' || !string_end(p) || size < 1) return -1;
    for (p++; *p != '"';) {
        char one[4];
        int count = 1, c = (unsigned char)*p++;
        if (c == '\\') {
            c = *p++;
            if (c == 'u') {
                if ((c = hex(p)) < 0) return -1;
                p += 4;
                if (c >= 0xd800 && c < 0xdc00 && p[0] == '\\' && p[1] == 'u') {
                    int low = hex(p + 2);
                    if (low >= 0xdc00 && low < 0xe000) { c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00); p += 6; }
                }
                if (!c || (c >= 0xd800 && c < 0xe000)) c = '?';
            } else c = c == 'n' || c == 't' || c == 'r' ? ' ' : c == 'b' || c == 'f' ? ' ' : c;
            if (c < 0x80) one[0] = (char)c;
            else if (c < 0x800) { one[0] = (char)(0xc0 | c >> 6); one[1] = (char)(0x80 | (c & 63)); count = 2; }
            else if (c < 0x10000) {
                one[0] = (char)(0xe0 | c >> 12); one[1] = (char)(0x80 | (c >> 6 & 63)); one[2] = (char)(0x80 | (c & 63)); count = 3;
            } else {
                one[0] = (char)(0xf0 | c >> 18); one[1] = (char)(0x80 | (c >> 12 & 63));
                one[2] = (char)(0x80 | (c >> 6 & 63)); one[3] = (char)(0x80 | (c & 63)); count = 4;
            }
        } else {
            one[0] = (char)c;
            for (int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0; more && (*p & 0xc0) == 0x80; more--) one[count++] = *p++;
        }
        if (n + count >= size) break;                   /* never half a letter */
        memcpy(out + n, one, count);
        n += count;
    }
    out[n] = 0;
    return n;
}

int json_label(const char *p, char *out, int size)
{
    int n = json_string(json_at(p, "simpleText"), out, size);
    if (n >= 0) return n;
    n = 0;
    if (size > 0) out[0] = 0;
    for (const char *run = json_first(json_at(p, "runs")); run && n < size - 1; run = json_next(run)) {
        int more = json_string(json_at(run, "text"), out + n, size - n);
        if (more > 0) n += more;
    }
    return n;
}

long long json_number(const char *p)
{
    if (!p) return 0;
    p = space(p);
    return strtoll(p + (*p == '"'), 0, 10);
}

int json_true(const char *p) { return p && !strncmp(space(p), "true", 4); }
