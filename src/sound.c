/* The interface of the firmware's libnvaudio.so, as its own MirrorLink service uses it (found by reading that code). */
#include "qnx.h"
#include "sound.h"

struct source { uint8_t kind[8]; u32 rate, rate_out, flags; };
static struct {
    int (*open)(void **, const char *), (*close)(void *), (*metadata)(void *, const struct source *, void *);
    int (*write)(void *, const void *, u32, const void *, u32);
} nv;
static void *device;
static u32 metadata[2];

int sound_open(void)
{
    static const struct source stereo = {{0, 0xc0, 0, 0, 2, 2, 0, 0}, SOUND_RATE, SOUND_RATE, 0};
    if (!nv.open) {
        void *lib = dlopen("libnvaudio.so", 1);
        if (!lib) { LOG("sound: %s\n", dlerror()); return -1; }
        nv.close = dlsym(lib, "nvaudio_pcm_close"); nv.write = dlsym(lib, "nvaudio_pcm_write");
        nv.metadata = dlsym(lib, "nvaudio_create_metadata");
        if (!nv.close || !nv.write || !nv.metadata || !(nv.open = dlsym(lib, "nvaudio_pcm_open"))) return -1;
    }
    int r = nv.open(&device, "MPL3");
    if (r) { LOG("sound: MPL3 does not open: %d\n", r); device = 0; return -1; }
    r = nv.metadata(device, &stereo, metadata);
    if (r) { LOG("sound: metadata %d\n", r); sound_close(); return -1; }
    return 0;
}

int sound_write(const int16_t samples[SOUND_BLOCK * 2])
{
    if (!device) return SOUND_FAILED;
    int r = nv.write(device, samples, SOUND_BLOCK * 4, metadata, 200);
    return !r ? SOUND_OK : r == 4 ? SOUND_NO_ROUTE : SOUND_FAILED;      /* 4: the connection is not active */
}

void sound_close(void)
{
    if (device) nv.close(device);
    device = 0;
}
