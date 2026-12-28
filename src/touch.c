/*
 * Touch input: from hmi/src/TouchRelay.java on 127.0.0.1, which passes on what
 * the HMI gets from the unit's DSIKeyPanel service. On a real unit nothing
 * listens on the RCC's port (10.0.0.16), only in the emulator. It speaks the ESO
 * comm protocol: 4-byte big-endian length, then a message whose first byte is
 * its kind. The exchange below repeats what the P4521 HMI sends.
 */
#include "qnx.h"
#include "touch.h"

enum { AGENT = 490,             /* our id on the bus; the HMI is 200 */
       REPLY_STUB = 1, ATTR_GESTURE2 = 20, SUBSCRIBE = 12, UPDATE_GESTURE2 = 42,
       SCALE = 2 };             /* the panel reports 640x320 units */
static const unsigned char KEYPANEL[16] = {0xbe,0xff,0x9a,0x63,0xa8,0xc2,0x50,0x3f,0x89,0x09,0xdd,0x71,0x57,0xfd,0xa6,0xdc};
static const unsigned char KEYPANEL_REPLY[16] = {0x5f,0xf7,0x91,0x8a,0xab,0xb4,0x54,0x5e,0x96,0x61,0xbd,0xbe,0xef,0x14,0x2e,0xd1};

static int (*p_recv)(int, void *, u32, int), (*p_send)(int, const void *, u32, int);
static int sock = -1;
static unsigned char in[2048];
static u32 have;

static u32 be32(const unsigned char *p) { return (u32)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static u32 be16(const unsigned char *p) { return p[0] << 8 | p[1]; }
static unsigned char *put(unsigned char *p, u32 v, int bytes) { while (bytes--) *p++ = v >> 8 * bytes; return p; }

static int send_message(const unsigned char *body, u32 n)
{
    unsigned char out[128];
    if (n > sizeof out - 4) return -1;
    memcpy(put(out, n, 4), body, n);
    return p_send(sock, out, n + 4, 0) == (int)(n + 4) ? 0 : -1;
}

int touch_open(void)
{
    void *lib = dlopen("libsocket.so.3", 1);
    int (*p_socket)(int, int, int) = lib ? dlsym(lib, "socket") : 0;
    int (*p_connect)(int, const void *, u32) = lib ? dlsym(lib, "connect") : 0;
    p_recv = lib ? dlsym(lib, "recv") : 0; p_send = lib ? dlsym(lib, "send") : 0;
    if (!p_socket || !p_connect || !p_recv || !p_send) return -1;
    static const unsigned char rcc[16] = {16, 2, 21402 >> 8, 21402 & 255, 127, 0, 0, 1};
    sock = p_socket(2, 1, 0);
    if (sock < 0 || p_connect(sock, rcc, sizeof rcc)) { LOG("touch: cannot reach the key panel service\n"); return -1; }
    fcntl(sock, 4, 2 | 0x80);                       /* F_SETFL, O_RDWR | O_NONBLOCK */
    const unsigned char hello[6] = {0, 5, AGENT >> 8, AGENT & 255, 0, 1};
    return send_message(hello, sizeof hello);
}

static int handle(const unsigned char *m, u32 n, struct touch *t)
{
    unsigned char b[64], *p = b;
    if (m[0] == 1) {                                /* hello answered: ask for the service */
        const unsigned char ready[2] = {2, 1};
        if (send_message(ready, 2)) return -1;
        p = put(p, 12, 1); p = put(p, AGENT, 2); p = put(p, 1, 2);
        memcpy(p, KEYPANEL, 16); p = put(p + 16, 0, 4);
        memcpy(p, KEYPANEL_REPLY, 16); p = put(p + 16, (u32)AGENT << 16 | 1, 4);
        p = put(p, REPLY_STUB, 2);
        return send_message(b, p - b);
    }
    if (m[0] == 13 && n >= 7) {                     /* connected: subscribe to gestures */
        u32 stub = be16(m + 3);
        p = put(p, 7, 1); p = put(p, stub, 2);
        if (send_message(b, p - b)) return -1;
        p = b; p = put(p, 6, 1); p = put(p, stub, 2); p = put(p, SUBSCRIBE, 2);
        p = put(p, 0, 1); p = put(p, 1, 4); p = put(p, ATTR_GESTURE2, 4);
        LOG("touch: subscribed\n");
        return send_message(b, p - b);
    }
    if (m[0] == 6 && n >= 42 && be16(m + 1) == REPLY_STUB && be16(m + 3) == UPDATE_GESTURE2) {
        /* keyboard, gesture, fingers, 1 byte, x, y, ..., validity; 0x80 marks the initial value */
        if (m[n - 1] & 0x80) return 0;
        t->action = be32(m + 9); t->x = be32(m + 18) * SCALE; t->y = be32(m + 22) * SCALE;
        return 1;
    }
    return 0;
}

int touch_poll(struct touch *t)
{
    if (sock < 0) return -1;
    int r = p_recv(sock, in + have, sizeof in - have, 0);
    if (r > 0) have += r;
    if (r == 0) { close(sock); sock = -1; return -1; }
    while (have >= 4) {
        u32 n = be32(in);
        if (n > sizeof in - 4) { close(sock); sock = -1; return -1; }
        if (have < n + 4) break;
        r = n ? handle(in + 4, n, t) : 0;
        have -= n + 4; memmove(in, in + 4 + n, have);
        if (r) return r;
    }
    return 0;
}
