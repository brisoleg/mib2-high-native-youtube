/* A file behind an http(s) address, read like a local one: a thread downloads ahead into memory. */
#ifndef MIBTUBE_NET_H
#define MIBTUBE_NET_H
#include <stdint.h>
struct net_file;
int net_is_url(const char *path);
struct net_file *net_open(const char *url);                     /* returns at once; NULL: no memory or no libcurl */
int net_read(struct net_file *, uint8_t *to, int size);         /* waits. 0: the end, < 0: failed or cancelled */
int64_t net_seek(struct net_file *, int64_t to);                /* < 0: cannot */
int64_t net_size(struct net_file *);                            /* waits for the answer. < 0: unknown */
void net_cancel(struct net_file *);                             /* from any thread: every wait ends now */
void net_close(struct net_file *);
/* A playlist (HLS, complete): its parts read as one stream. net_seek reaches only what is still in memory; for the rest: */
struct net_file *net_open_list(const char *url);
int net_length(struct net_file *);                      /* ms; waits for the playlist; < 0: failed */
int net_part(struct net_file *, int ms);                /* goes on from the part that holds ms; when it begins, < 0: failed */
int64_t net_tell(struct net_file *);
int net_loaded(struct net_file *);                      /* a playlist: loaded without a gap up to here, ms */
/* One request and its whole answer in memory, a 0 behind it; free() it. NULL: failed. post NULL: a GET. headers: a list
 * that ends with NULL, or NULL. *session (NULL at first) keeps the connection for the next one; net_end closes it. */
char *net_fetch(void **session, const char *url, const char *const *headers, const char *post, int *size, const volatile int *stop);
/* The same for requests with a secret in them: never redirected, and an answer that says no comes back too. *code: 0, or HTTP's */
char *net_ask(void **session, const char *url, const char *const *headers, const char *post, long *code, const volatile int *stop);
void net_end(void **session);
void net_certificates(const char *file);                        /* the list of authorities to trust (PEM) */
#endif
