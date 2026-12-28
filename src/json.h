/* Looks things up in a JSON text without building a tree. Every function accepts NULL and then finds nothing. */
#ifndef MIBTUBE_JSON_H
#define MIBTUBE_JSON_H
const char *json_end(const char *value);                        /* just behind the value; NULL: damaged */
const char *json_at(const char *value, const char *path);       /* "a.b.0.c"; NULL: not there */
const char *json_first(const char *array), *json_next(const char *item);        /* NULL: no more */
int json_string(const char *value, char *out, int size);        /* UTF-8, cut to fit; the length, < 0: no string */
int json_label(const char *value, char *out, int size);         /* YouTube's {"simpleText"} or {"runs":[{"text"}]} */
long long json_number(const char *value);                       /* also "123"; 0: none */
int json_true(const char *value);
#endif
