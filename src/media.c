/*
 * MP4 player core on FFmpeg: one thread reads the file, one decodes the picture, one decodes and plays the sound.
 * The sound is the clock: a picture is shown when the sound that belongs to it leaves the audio driver.
 * Picture and sound may come from two files (YouTube): the reading thread reads whichever is behind.
 * "hls:ADDRESS" is a playlist: many small MPEG-TS or AAC files, read as one. FFmpeg cannot seek there, so a jump opens
 * the demuxer again at the right part. Only the reading thread touches the demuxers; packets carry microseconds.
 * A file from the network is opened on the reading thread, and play waits when too little has come (`starved`).
 * Everything shared is under one lock. A seek raises `serial`; whatever carries an older number is thrown away.
 */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
#include <pthread.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "media.h"
#include "net.h"
#include "priority.h"
#include "sound.h"

#define LOG(...) do { char l_[200]; int n_ = snprintf(l_, sizeof l_, "mibtube: " __VA_ARGS__); \
                      n_ = write(1, l_, n_ < (int)sizeof l_ ? n_ : (int)sizeof l_ - 1); (void)n_; } while (0)
enum { PACKETS = 256, PACKET_BYTES = 6 << 20, PICTURES = 4, LATE_MS = 80, VIDEO_THREADS = 3,
       REFILL_MS = 2000 };                          /* from the network: go on when this much is there */

struct queue { AVPacket *packet[PACKETS]; int serial[PACKETS], first, count, bytes; };
struct picture { uint8_t *pixels; int64_t ms; int serial; };
struct source {
    AVFormatContext *file; struct net_file *net;
    int ended, list;
    int64_t shift; int fresh;                       /* us, added to its times; fresh: still to be found out */
    int64_t begins;                                 /* us: when the first packet is due */
};
struct stream { struct source *from; int index; AVCodecContext *codec; struct queue queue; int done; };

static pthread_mutex_t lock;
static pthread_cond_t changed;
static pthread_t reader, video_worker, audio_worker;
static struct {
    struct source source[2];                        /* the second: sound of its own */
    int sources;
    struct stream video, audio;                     /* index < 0: there is none */
    enum media_state state;
    int length_ms;
    int broken;                                     /* the connection was lost for good */
    int stop, paused, serial, seek_ms;              /* seek_ms < 0: nothing to do */
    int discard_ms;                                 /* after a seek: nothing earlier than this is shown or played */
    int64_t clock_ms, clock_at;                     /* the position clock_ms was reached at the time clock_at */
    int running, sound_active, late;                /* late: how long the picture has been behind */
    int remote, starved;                            /* starved: waiting for the network */
    struct picture picture[PICTURES + 1];           /* one more than queued: the one being shown */
    int first, count, shown_serial, width, height;
    unsigned decoded, dropped, shown, no_route, worst_ms;
} m;
static char file_path[8192];
int (*media_resolve)(const char *, char *, int, const volatile int *);
static int started;

static int64_t now_us(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static int64_t now_ms(void) { return now_us() / 1000; }

static void quiet(void *a, int level, const char *format, va_list args)
{
    char line[160];
    (void)a;
    if (level > AV_LOG_ERROR) return;
    vsnprintf(line, sizeof line, format, args);
    LOG("ffmpeg: %s%s", line, strchr(line, '\n') ? "" : "\n");
}

static void init_once(void)
{
    static int done;
    if (done) return;
    pthread_mutex_init(&lock, 0);
    pthread_cond_init(&changed, 0);
    av_log_set_callback(quiet);
    done = 1;
}

/* ---- file ---- */
static int file_read(void *fd, uint8_t *to, int size)
{
    int n = read((int)(intptr_t)fd, to, size);
    return n > 0 ? n : n == 0 ? AVERROR_EOF : AVERROR(EIO);
}

static int64_t file_seek(void *fd, int64_t to, int whence)
{
    if (whence & AVSEEK_SIZE) {
        int64_t here = lseek((int)(intptr_t)fd, 0, SEEK_CUR), size = lseek((int)(intptr_t)fd, 0, SEEK_END);
        lseek((int)(intptr_t)fd, here, SEEK_SET);
        return size;
    }
    return lseek((int)(intptr_t)fd, to, whence & 3);
}

static int url_read(void *file, uint8_t *to, int size)
{
    int n = net_read(file, to, size);
    return n > 0 ? n : n == 0 ? AVERROR_EOF : AVERROR(EIO);
}

static int64_t url_seek(void *file, int64_t to, int whence)
{
    if (whence & AVSEEK_SIZE) return net_size(file);
    return (whence & 3) == SEEK_SET ? net_seek(file, to) : -1;      /* what FFmpeg uses */
}

/* The caller closes the net_file itself, after this. */
static AVFormatContext *url_open(struct net_file *from, const char *format)      /* format 0: finds out, can seek */
{
    AVFormatContext *file = avformat_alloc_context();
    uint8_t *buffer = av_malloc(1 << 16);
    AVIOContext *io = buffer ? avio_alloc_context(buffer, 1 << 16, 0, from, url_read, 0, format ? 0 : url_seek) : 0;
    if (!file || !io) { av_free(buffer); avformat_free_context(file); return 0; }
    file->pb = io;
    if (format) file->max_analyze_duration = 300000;        /* us; what is inside is known, only the size and the rate are not */
    if (avformat_open_input(&file, 0, format ? av_find_input_format(format) : 0, 0) < 0) { av_freep(&io->buffer); avio_context_free(&io); return 0; }
    return file;
}

static void url_close(AVFormatContext **file)
{
    if (!*file) return;
    AVIOContext *io = (*file)->pb;
    avformat_close_input(file);
    if (io) { av_freep(&io->buffer); avio_context_free(&io); }
}

/* Opens a playlist's demuxer at the part that holds ms. 0: done */
static int list_open(struct source *s, int ms)
{
    uint8_t tag[256];
    int n = 0, at = net_part(s->net, ms), r;
    int64_t beginning = net_tell(s->net);
    if (at < 0) return -1;
    while (n < 10 && (r = net_read(s->net, tag + n, 10 - n)) > 0) n += r;
    if (n < 10) return -1;
    s->begins = at * 1000LL; s->fresh = 1;
    int sound = !memcmp(tag, "ID3", 3);
    if (sound) {                                            /* tells the exact time: "PRIV" .. name, 0, 8 bytes at 90 kHz */
        static const char name[] = "com.apple.streaming.transportStreamTimestamp";
        int size = 10 + (tag[6] << 21 | tag[7] << 14 | tag[8] << 7 | tag[9]);
        while (n < size && n < (int)sizeof tag && (r = net_read(s->net, tag + n, (size < (int)sizeof tag ? size : (int)sizeof tag) - n)) > 0) n += r;
        for (int i = 10; i + (int)sizeof name + 8 <= n; i++) if (!memcmp(tag + i, name, sizeof name)) {
            int64_t t = 0;
            for (int k = 0; k < 8; k++) t = t << 8 | tag[i + sizeof name + k];
            t = t * 100 / 9;
            if (t > s->begins - 1000000 && t < s->begins + 1000000) s->begins = t;
        }
    } else sound = tag[0] == 0xff;
    if (net_seek(s->net, beginning) < 0) return -1;
    if (!(s->file = url_open(s->net, sound ? "aac" : "mpegts"))) return -1;
    /* bare AAC has no times: FFmpeg counts them once it knows the sample rate. The picture's size is needed once */
    return (sound || m.state == MEDIA_OPENING) && avformat_find_stream_info(s->file, 0) < 0 ? -1 : 0;
}

static void file_close(AVFormatContext **file)
{
    if (!*file) return;
    AVIOContext *io = (*file)->pb;
    avformat_close_input(file);
    if (io) { close((int)(intptr_t)io->opaque); av_freep(&io->buffer); avio_context_free(&io); }
}

static AVFormatContext *file_open(const char *path)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    AVFormatContext *file = avformat_alloc_context();
    uint8_t *buffer = av_malloc(1 << 16);
    AVIOContext *io = buffer ? avio_alloc_context(buffer, 1 << 16, 0, (void *)(intptr_t)fd, file_read, 0, file_seek) : 0;
    if (!file || !io) { av_free(buffer); avformat_free_context(file); close(fd); return 0; }
    file->pb = io;
    if (avformat_open_input(&file, 0, 0, 0) < 0) {          /* frees the context, not our reader */
        close(fd); av_freep(&io->buffer); avio_context_free(&io);
        return 0;
    }
    return file;
}

static int find(AVFormatContext *file, enum AVMediaType type)
{
    for (unsigned i = 0; i < file->nb_streams; i++) {
        AVStream *s = file->streams[i];
        if (s->codecpar->codec_type == type && !(s->disposition & AV_DISPOSITION_ATTACHED_PIC) &&
            avcodec_find_decoder(s->codecpar->codec_id)) return (int)i;
    }
    return -1;
}

int media_probe(const char *path, struct media_info *info)
{
    init_once();
    AVFormatContext *file = file_open(path);
    if (!file) return -1;
    int video = find(file, AVMEDIA_TYPE_VIDEO);
    memset(info, 0, sizeof *info);
    if (video >= 0) {
        const AVDictionaryEntry *title = av_dict_get(file->metadata, "title", 0, 0);
        if (title) snprintf(info->title, sizeof info->title, "%s", title->value);
        const AVStream *v = file->streams[video];
        info->seconds = v->duration > 0 ? (int)av_rescale_q(v->duration, v->time_base, (AVRational){1, 1}) : 0;
        info->width = file->streams[video]->codecpar->width;
        info->height = file->streams[video]->codecpar->height;
        info->sound = find(file, AVMEDIA_TYPE_AUDIO) >= 0;
    }
    file_close(&file);
    return video >= 0 ? 0 : -1;
}

/* ---- packets ---- */
static void drop_packets(struct queue *q)
{
    for (; q->count; q->count--, q->first = (q->first + 1) % PACKETS) av_packet_free(&q->packet[q->first]);
    q->bytes = 0;
}

static int full(void)
{
    return m.video.queue.count >= PACKETS - 1 || m.audio.queue.count >= PACKETS - 1 ||
           m.video.queue.bytes + m.audio.queue.bytes > PACKET_BYTES;
}

static int64_t frame_time(int64_t us) { return us == AV_NOPTS_VALUE ? -1 : us / 1000; }
static int all_ended(void) { return m.source[0].ended && (m.sources < 2 || m.source[1].ended); }

/* Do the next pictures and sounds last for a while? With the lock held. */
static int lasts(const struct stream *s)
{
    const struct queue *q = &s->queue;
    if (s->index < 0 || s->from->ended) return 1;
    if (q->count < 2 || q->serial[q->first] != m.serial) return 0;
    return frame_time(q->packet[(q->first + q->count - 1) % PACKETS]->dts) - frame_time(q->packet[q->first]->dts) >= REFILL_MS;
}

static int enough(void) { return all_ended() || full() || (lasts(&m.audio) && (m.sources < 2 || lasts(&m.video))); }

static int start_playing(void);

static void *read_file(void *arg)
{
    (void)arg;
    run_at(IN_BACKGROUND);                                  /* the decoders and the downloads too: started from here */
    if (start_playing()) return 0;
    AVPacket *packet = av_packet_alloc();
    int64_t reached[2] = {-1, -1};                          /* ms */
    while (packet) {
        pthread_mutex_lock(&lock);
        while (!m.stop && m.seek_ms < 0 && (all_ended() || full())) pthread_cond_wait(&changed, &lock);
        int stop = m.stop, seek = m.seek_ms, serial = m.serial;
        m.seek_ms = -1;
        if (seek >= 0) { drop_packets(&m.video.queue); drop_packets(&m.audio.queue); m.source[0].ended = m.source[1].ended = 0; reached[0] = reached[1] = -1; }
        int one = m.sources > 1 && (m.source[0].ended || (!m.source[1].ended && reached[1] < reached[0]));
        struct source *from = m.source + one;
        pthread_mutex_unlock(&lock);
        if (stop) break;
        for (int i = 0; seek >= 0 && i < m.sources; i++)
            if (m.source[i].list ? (url_close(&m.source[i].file), list_open(m.source + i, seek)) :
                avformat_seek_file(m.source[i].file, -1, INT64_MIN, seek * 1000LL, seek * 1000LL, 0) < 0)
                LOG("seek to %d ms failed\n", seek);
        int r = from->file ? av_read_frame(from->file, packet) : AVERROR(EIO);
        struct stream *s = r < 0 ? 0 : from == m.video.from && packet->stream_index == m.video.index ? &m.video :
                           from == m.audio.from && packet->stream_index == m.audio.index ? &m.audio : 0;
        if (s) {
            av_packet_rescale_ts(packet, from->file->streams[packet->stream_index]->time_base, AV_TIME_BASE_Q);
            if (from->fresh && packet->pts != AV_NOPTS_VALUE) { from->shift = from->begins - packet->pts; from->fresh = 0; }
            if (packet->pts != AV_NOPTS_VALUE) packet->pts += from->shift;
            if (packet->dts != AV_NOPTS_VALUE) { packet->dts += from->shift; reached[one] = frame_time(packet->dts); }
        }
        pthread_mutex_lock(&lock);
        if (r < 0) { if (m.seek_ms < 0) from->ended = 1; if (r != AVERROR_EOF && !m.stop) { LOG("reading failed: %d\n", r); m.broken = m.remote; } }
        else if (s && m.seek_ms < 0 && !(packet->flags & AV_PKT_FLAG_CORRUPT)) {     /* corrupt: cut off by a cancel */
            int at = (s->queue.first + s->queue.count) % PACKETS;
            if ((s->queue.packet[at] = av_packet_clone(packet))) {
                s->queue.serial[at] = serial; s->queue.count++; s->queue.bytes += packet->size;
            }
        }
        if (m.starved && enough()) m.starved = 0;
        pthread_cond_broadcast(&changed);
        pthread_mutex_unlock(&lock);
        av_packet_unref(packet);
    }
    av_packet_free(&packet);
    return 0;
}

static int64_t position(void);
static void set_clock(int64_t);

/* The decoder is too slow and more than a second behind the sound: go on at the last picture that needs no other one and is
 * due by now or soon. Without this the picture falls behind without end. 1: left some out. With the lock held. */
static int catch_up(struct queue *q)
{
    int64_t now = position();
    int to = 0;
    if (!m.running || !q->count || q->serial[q->first] != m.serial) return 0;
    if (now - frame_time(q->packet[q->first]->dts) < 1000) return 0;
    for (int i = 1; i < q->count; i++) {
        int at = (q->first + i) % PACKETS;
        if (q->serial[at] != m.serial || frame_time(q->packet[at]->dts) > now + 1000) break;
        if (q->packet[at]->flags & AV_PKT_FLAG_KEY) to = i;
    }
    for (int i = 0; i < to; i++) {
        q->bytes -= q->packet[q->first]->size;
        av_packet_free(&q->packet[q->first]);
        q->first = (q->first + 1) % PACKETS; q->count--; m.dropped++;
    }
    return to > 0;
}

/* The next decoded frame of a stream. 1: a frame, 0: no more until a seek, -1: stop. *serial is the frame's number. */
static int next_frame(struct stream *s, AVFrame *frame, int *serial)
{
    for (;;) {
        int r = avcodec_receive_frame(s->codec, frame);
        if (!r) return 1;
        pthread_mutex_lock(&lock);
        while (!m.stop && !s->queue.count && !(s->from->ended && m.seek_ms < 0)) {
            if (m.remote && (m.sources > 1 || s == (m.audio.index >= 0 ? &m.audio : &m.video))) {
                if (!m.starved && m.running && s == &m.video) { set_clock(position()); m.running = 0; }
                m.starved = 1;
            }
            pthread_cond_wait(&changed, &lock);
        }
        if (m.stop) { pthread_mutex_unlock(&lock); return -1; }
        AVPacket *packet = 0;
        int discard = m.discard_ms, number = m.serial, left_out = s == &m.video && number == *serial && catch_up(&s->queue);
        if (s->queue.count) {
            packet = s->queue.packet[s->queue.first]; number = s->queue.serial[s->queue.first];
            s->queue.first = (s->queue.first + 1) % PACKETS; s->queue.count--; s->queue.bytes -= packet->size;
            pthread_cond_broadcast(&changed);
        }
        pthread_mutex_unlock(&lock);
        if (left_out) avcodec_flush_buffers(s->codec);
        if (number != *serial) { avcodec_flush_buffers(s->codec); *serial = number; if (!packet) continue; }
        if (!packet && r == AVERROR_EOF) return 0;
        if (s == &m.video) {
            /* 720p: no smoothing of blocks in B frames, the unit has no time for it. In the others it stays: what is left out
             * there adds up until the next key frame. Far behind: none at all, later without the frames nobody refers to.
             * These also on the way from the last key frame to the place of a seek: nobody sees them */
            int before = packet && packet->pts != AV_NOPTS_VALUE && frame_time(packet->pts) < discard - 40;
            s->codec->skip_loop_filter = m.late > 5 ? AVDISCARD_ALL : s->codec->height > 540 ? AVDISCARD_BIDIR : AVDISCARD_DEFAULT;
            s->codec->skip_frame = m.late > 30 || before ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
        }
        avcodec_send_packet(s->codec, packet);              /* a damaged packet is skipped; none = drain */
        av_packet_free(&packet);
    }
}

/* After the end of the stream: wait for a seek. 0 when it came, -1: stop. */
static int wait_for_seek(struct stream *s, int serial)
{
    pthread_mutex_lock(&lock);
    if (serial == m.serial) { s->done = 1; pthread_cond_broadcast(&changed); }
    while (!m.stop && serial == m.serial) pthread_cond_wait(&changed, &lock);
    int stop = m.stop;
    pthread_mutex_unlock(&lock);
    return stop ? -1 : 0;
}

static int64_t frame_ms(const AVFrame *f) { return frame_time(f->best_effort_timestamp); }

/* ---- clock; all with the lock held ---- */
static int64_t position(void)
{
    int64_t past = m.running ? now_ms() - m.clock_at : 0;
    if (m.sound_active && past > 250) past = 250;           /* the sound has stalled: do not run away from it */
    return m.clock_ms + past;
}

static void set_clock(int64_t ms) { m.clock_ms = ms; m.clock_at = now_ms(); }

/* ---- picture ---- */
static void *decode_video(void *arg)
{
    AVFrame *f = av_frame_alloc();
    struct SwsContext *scale = 0;
    int serial = 0, r;
    (void)arg;
    while ((r = next_frame(&m.video, f, &serial)) >= 0) {
        if (!r) { if (wait_for_seek(&m.video, serial)) break; continue; }
        int64_t ms = frame_ms(f);
#ifdef SLOW_US
        usleep(SLOW_US);                                    /* tools/slow-test.sh: a processor that cannot keep up */
#endif
        pthread_mutex_lock(&lock);
        m.decoded++;
        int behind = m.running ? (int)(position() - ms) : 0;
        int skip = serial != m.serial || ms < m.discard_ms - 20 || (behind > LATE_MS && m.count);
        if (skip && serial == m.serial && ms >= m.discard_ms - 20) m.dropped++;
        while (!skip && !m.stop && m.count == PICTURES && serial == m.serial) pthread_cond_wait(&changed, &lock);
        int at = (m.first + m.count) % (PICTURES + 1);
        pthread_mutex_unlock(&lock);
        m.late = behind > LATE_MS ? m.late + 1 : m.late > 0 ? m.late - 1 : 0;       /* only this thread uses it */
        if (skip) { av_frame_unref(f); continue; }
        if (f->width == m.width && f->height == m.height) {
            scale = sws_getCachedContext(scale, f->width, f->height, f->format, m.width, m.height, AV_PIX_FMT_BGRA,
                                         SWS_FAST_BILINEAR, 0, 0, 0);
            uint8_t *to[4] = {m.picture[at].pixels};
            int stride[4] = {m.width * 4};
            if (scale) sws_scale(scale, (const uint8_t *const *)f->data, f->linesize, 0, f->height, to, stride);
            pthread_mutex_lock(&lock);
            if (serial == m.serial) { m.picture[at].ms = ms; m.picture[at].serial = serial; m.count++; }
            pthread_cond_broadcast(&changed);
            pthread_mutex_unlock(&lock);
        }
        av_frame_unref(f);
    }
    sws_freeContext(scale);
    av_frame_free(&f);
    return 0;
}

const uint8_t *media_picture(int lead, int *width, int *height)
{
    if (!started) return 0;
    const uint8_t *result = 0;
    pthread_mutex_lock(&lock);
    /* pictures of an older position */
    while (m.count && m.picture[m.first].serial != m.serial) {
        m.first = (m.first + 1) % (PICTURES + 1); m.count--;
        pthread_cond_broadcast(&changed);
    }
    if (m.count && m.video.index >= 0) {
        int fresh = m.shown_serial != m.serial;             /* the first one after a start or a seek: at once */
        if (m.audio.index < 0 && !m.paused && !m.running && !m.starved) { set_clock(m.picture[m.first].ms); m.running = 1; }
        int64_t now = position() + (m.running ? lead : 0);
        int take = fresh ? 1 : 0;
        if (!fresh) while (take < m.count && m.picture[(m.first + take) % (PICTURES + 1)].ms <= now) take++;
        if (take) {
            struct picture *p = &m.picture[(m.first + take - 1) % (PICTURES + 1)];
            result = p->pixels;
            *width = m.width; *height = m.height;
            if (!fresh) {
                unsigned off = (unsigned)(now - p->ms);
                if (off > m.worst_ms) m.worst_ms = off;
            }
            m.first = (m.first + take) % (PICTURES + 1);    /* the slot just behind `first` is never written */
            m.count -= take; m.dropped += take - 1; m.shown++; m.shown_serial = m.serial;
            pthread_cond_broadcast(&changed);           /* only now: this is asked hundreds of times a second */
        }
    }
    if (m.state == MEDIA_READY && all_ended() && m.seek_ms < 0 && !m.count &&
        (m.video.index < 0 || m.video.done) && (m.audio.index < 0 || m.audio.done)) {
        m.state = m.broken ? MEDIA_FAILED : MEDIA_ENDED; set_clock(position()); m.running = 0;
    }
    pthread_mutex_unlock(&lock);
    return result;
}

/* ---- sound ---- */
/* Plays one block that ends at end_ms. Returns 0, or -1 when the block is no longer wanted. */
static int play(const int16_t *block, int64_t end_ms, int serial, int device)
{
    static int64_t queued_until;                            /* us: when the driver will have played what it has */
    static int no_route_ms;
    const int length = SOUND_BLOCK * 1000000LL / SOUND_RATE, all = SOUND_BLOCKS * length;
    int64_t before, now;
    int r;
    for (;;) {
        pthread_mutex_lock(&lock);
        /* begin only together with the picture */
        while (!m.stop && serial == m.serial && (m.paused || m.starved ||
               (m.video.index >= 0 && !m.video.done && m.shown_serial != m.serial))) {
            no_route_ms = 0;
            pthread_cond_wait(&changed, &lock);
        }
        int wanted = !m.stop && serial == m.serial;
        pthread_mutex_unlock(&lock);
        if (!wanted) return -1;
        before = now_us();
        r = device ? sound_write(block) : SOUND_FAILED;
        now = now_us();
        if (r != SOUND_NO_ROUTE || no_route_ms >= 1500) break;
        usleep(5000);       /* the route is set just after the HMI lets us start: do not lose the beginning */
        no_route_ms += (int)(now_us() - before) / 1000;
    }
    if (queued_until < before) queued_until = before;
    queued_until += length;
    if (r == SOUND_OK) {
        no_route_ms = 0;
        if (now - before > 2000 || queued_until > now + all) queued_until = now + all;      /* it waited: all are full */
    } else if (queued_until > now + all) {                  /* nobody hears us: keep the time ourselves */
        usleep((unsigned)(queued_until - now - all));
        now = now_us();
    }
    pthread_mutex_lock(&lock);
    if (r != SOUND_OK) m.no_route++;
    if (serial == m.serial && !m.paused) {
        int64_t heard = end_ms - (queued_until - now) / 1000, error = heard - position();
        if (!m.running || error > 60 || error < -60) set_clock(heard);
        else set_clock(position() + error / 4);             /* small steps: the picture must not jump */
        m.running = 1; m.sound_active = 1;
    }
    pthread_mutex_unlock(&lock);
    return 0;
}

static void *decode_audio(void *arg)
{
    AVFrame *f = av_frame_alloc();
    SwrContext *convert = 0;
    static int16_t samples[(8192 + SOUND_BLOCK) * 2];
    int serial = 0, r, have = 0, device = !sound_open(), rate = 0, channels = 0;
    (void)arg;
    run_at(FOR_SOUND);
    while ((r = next_frame(&m.audio, f, &serial)) >= 0) {
        static int samples_serial;
        if (!r) {
            if (have) { memset(samples + have * 2, 0, (SOUND_BLOCK - have) * 4); play(samples, position(), serial, device); }
            have = 0;
            pthread_mutex_lock(&lock);
            if (serial == m.serial) m.sound_active = 0;     /* the clock runs on for the rest of the picture */
            pthread_mutex_unlock(&lock);
            if (wait_for_seek(&m.audio, serial)) break;
            continue;
        }
        if (samples_serial != serial) { have = 0; samples_serial = serial; }
        int64_t ms = frame_ms(f);
        pthread_mutex_lock(&lock);
        int skip = serial != m.serial || ms < m.discard_ms;
        pthread_mutex_unlock(&lock);
        if (!skip && (rate != f->sample_rate || channels != f->ch_layout.nb_channels)) {
            AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
            swr_free(&convert);
            if (swr_alloc_set_opts2(&convert, &stereo, AV_SAMPLE_FMT_S16, SOUND_RATE, &f->ch_layout, f->format,
                                    f->sample_rate, 0, 0) < 0 || swr_init(convert) < 0) { LOG("sound: format\n"); skip = 1; }
            rate = f->sample_rate; channels = f->ch_layout.nb_channels;
        }
        if (!skip) {
            uint8_t *to[1] = {(uint8_t *)(samples + have * 2)};
            int64_t start = ms - have * 1000 / SOUND_RATE - swr_get_delay(convert, 1000);
            int n = swr_convert(convert, to, 8192, (const uint8_t *const *)f->extended_data, f->nb_samples), used = 0;
            have += n > 0 ? n : 0;
            for (; have - used >= SOUND_BLOCK; used += SOUND_BLOCK)
                if (play(samples + used * 2, start + (used + SOUND_BLOCK) * 1000LL / SOUND_RATE, serial, device)) { used = have; break; }
            have -= used;
            memmove(samples, samples + used * 2, have * 4);
        }
        av_frame_unref(f);
    }
    if (device) sound_close();
    swr_free(&convert);
    av_frame_free(&f);
    return 0;
}

/* ---- control ---- */
static AVCodecContext *codec_open(const struct stream *s, int threads)
{
    const AVStream *stream = s->from->file->streams[s->index];
    const AVCodecParameters *p = stream->codecpar;
    const AVCodec *decoder = avcodec_find_decoder(p->codec_id);
    AVCodecContext *c = avcodec_alloc_context3(decoder);
    if (c) c->thread_count = threads;
    if (c && (avcodec_parameters_to_context(c, p) < 0 || avcodec_open2(c, decoder, 0) < 0)) avcodec_free_context(&c);
    if (c) c->pkt_timebase = AV_TIME_BASE_Q;
    return c;
}

static int open_sources(void)
{
    static char list[sizeof file_path];
    int64_t begun = now_ms();
    if (!m.remote) return (m.source[0].file = file_open(file_path)) ? 0 : -1;
    if (!strncmp(file_path, "hls:", 4) || net_is_url(file_path)) strcpy(list, file_path);
    else if (media_resolve(file_path, list, sizeof list, &m.stop)) return -1;
    int found = (int)(now_ms() - begun);
    char *address[2] = {list, strchr(list, ' ')};
    if (address[1]) { *address[1]++ = 0; m.sources = 2; }
    for (int i = 0; i < m.sources; i++) {                   /* both begin to load */
        m.source[i].list = !strncmp(address[i], "hls:", 4);
        struct net_file *net = m.source[i].list ? net_open_list(address[i] + 4) : net_open(address[i]);
        if (!net) return -1;
        pthread_mutex_lock(&lock);
        m.source[i].net = net;
        if (m.stop) net_cancel(net);                        /* media_close came before it could see this one */
        pthread_mutex_unlock(&lock);
    }
    for (int i = 0; i < m.sources; i++) {
        struct source *s = m.source + i;
        if (s->list) { if (list_open(s, m.discard_ms)) return -1; }
        else if (!(s->file = url_open(s->net, 0))) return -1;
    }
    LOG("the address took %d ms, the beginning %d ms\n", found, (int)(now_ms() - begun) - found);
    return 0;
}

static int prepare(void)
{
    if (open_sources()) return -1;
    m.video.from = m.source; m.audio.from = m.source + m.sources - 1;
    int video = find(m.video.from->file, AVMEDIA_TYPE_VIDEO), audio = find(m.audio.from->file, AVMEDIA_TYPE_AUDIO);
    for (int i = 0; i < m.sources; i++) {                   /* two files count from the same 0, one from its beginning */
        const AVFormatContext *file = m.source[i].file;
        if (!m.source[i].list && m.sources < 2 && file->start_time != AV_NOPTS_VALUE) m.source[i].shift = -file->start_time;
    }
    pthread_mutex_lock(&lock);
    m.video.index = video; m.audio.index = audio;
    if (m.source[0].list) { m.length_ms = net_length(m.source[0].net); if (m.seek_ms == m.discard_ms) m.seek_ms = -1; }
    else if (video >= 0) {
        const AVStream *v = m.source[0].file->streams[video];
        m.length_ms = v->duration > 0 ? (int)av_rescale_q(v->duration, v->time_base, (AVRational){1, 1000}) : 0;
    }
    pthread_mutex_unlock(&lock);
    if (video < 0 || !(m.video.codec = codec_open(&m.video, VIDEO_THREADS))) return -1;
    if (audio >= 0 && !(m.audio.codec = codec_open(&m.audio, 1))) m.audio.index = -1;
    m.width = m.video.codec->width; m.height = m.video.codec->height;
    if (m.width < 16 || m.height < 16 || m.width > 1920 || m.height > 1088) return -1;
    for (int i = 0; i <= PICTURES; i++) if (!(m.picture[i].pixels = av_malloc(m.width * m.height * 4 + MEDIA_SPARE))) return -1;
    return 0;
}

static int thread(pthread_t *t, void *(*run)(void *))
{
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 512 * 1024);
    int r = pthread_create(t, &a, run, 0);
    pthread_attr_destroy(&a);
    if (r) LOG("no thread: %d\n", r);
    return r;
}

static int running_threads;

/* On the reading thread: the network may let us wait. */
static int start_playing(void)
{
    int64_t begun = now_ms();
    int bad = prepare();
    pthread_mutex_lock(&lock);                              /* the decoders wait for it: the screen sees all or nothing */
    if (bad && !m.stop) LOG("cannot play %s\n", file_path);
    if (!bad && !(bad = thread(&video_worker, decode_video))) {
        running_threads = 2;
        if (m.audio.index >= 0) { if (thread(&audio_worker, decode_audio)) m.audio.index = -1; else running_threads = 3; }
        LOG("playing %s: %dx%d, sound %s, opened in %d ms\n", file_path, m.width, m.height, m.audio.index < 0 ? "none" : "yes",
            (int)(now_ms() - begun));
    }
    m.state = bad ? MEDIA_FAILED : MEDIA_READY;
    pthread_mutex_unlock(&lock);
    return bad ? -1 : 0;
}

void media_open(const char *path, int start_ms)
{
    init_once();
    media_close();
    memset(&m, 0, sizeof m);
    snprintf(file_path, sizeof file_path, "%s", path);
    m.paused = 1; m.serial = 1; m.sources = 1; m.video.index = m.audio.index = -1;
    started = 1;
    m.seek_ms = start_ms > 0 ? start_ms : -1; m.discard_ms = start_ms; m.clock_ms = start_ms;
    m.remote = net_is_url(path) || !strncmp(path, "hls:", 4) || (path[0] != '/' && media_resolve);
    m.state = MEDIA_OPENING;
    running_threads = 1;                                    /* before the thread itself raises it */
    if (thread(&reader, read_file)) { running_threads = 0; m.state = MEDIA_FAILED; }
}

void media_close(void)
{
    if (!started) return;
    pthread_mutex_lock(&lock);
    __atomic_store_n(&m.stop, 1, __ATOMIC_RELAXED);
    pthread_cond_broadcast(&changed);
    for (int i = 0; i < 2; i++) if (m.source[i].net) net_cancel(m.source[i].net);
    pthread_mutex_unlock(&lock);
    if (running_threads > 0) pthread_join(reader, 0);
    if (running_threads > 1) pthread_join(video_worker, 0);
    if (running_threads > 2) pthread_join(audio_worker, 0);
    running_threads = 0;
    media_report();
    drop_packets(&m.video.queue); drop_packets(&m.audio.queue);
    avcodec_free_context(&m.video.codec); avcodec_free_context(&m.audio.codec);
    for (int i = 0; i <= PICTURES; i++) av_freep(&m.picture[i].pixels);
    for (int i = 0; i < 2; i++) {
        struct source *s = m.source + i;
        if (s->net) { url_close(&s->file); net_close(s->net); s->net = 0; } else file_close(&s->file);
    }
    started = 0;
}

void media_pause(int paused)
{
    if (!started) return;
    pthread_mutex_lock(&lock);
    if (paused && !m.paused) { set_clock(position()); m.running = 0; }
    m.paused = paused;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}

void media_seek(int ms)
{
    if (!started || m.state == MEDIA_FAILED || m.state == MEDIA_OPENING) return;
    pthread_mutex_lock(&lock);
    m.broken = 0; m.serial++; m.seek_ms = m.discard_ms = ms < 0 ? 0 : ms;
    m.video.done = m.audio.done = 0; m.source[0].ended = m.source[1].ended = 0; m.count = 0; m.sound_active = 0;
    set_clock(m.seek_ms); m.running = 0; m.state = MEDIA_READY;
    pthread_cond_broadcast(&changed);
    pthread_mutex_unlock(&lock);
}

enum media_state media_state(void)
{
    if (!started) return MEDIA_NONE;
    pthread_mutex_lock(&lock);
    enum media_state now = m.state;
    pthread_mutex_unlock(&lock);
    return now;
}

int media_position(void)
{
    if (!started) return 0;
    pthread_mutex_lock(&lock);
    int64_t p = position();
    pthread_mutex_unlock(&lock);
    return p < 0 ? 0 : (int)p;
}

int media_length(void)
{
    if (!started || (m.state != MEDIA_READY && m.state != MEDIA_ENDED)) return 0;
    return m.length_ms;
}

int media_loading(void)
{
    return started && (m.state == MEDIA_OPENING || (m.state == MEDIA_READY && (m.starved || (m.video.index >= 0 && m.shown_serial != m.serial))));
}

int media_loaded(void)
{
    int ms = 0;
    if (!started) return 0;
    pthread_mutex_lock(&lock);                              /* the files are closed only after the state has changed */
    for (int i = 0; m.state == MEDIA_READY && i < m.sources; i++)
        if (m.source[i].list) { int one = net_loaded(m.source[i].net); if (!i || one < ms) ms = one; }
    pthread_mutex_unlock(&lock);
    return ms;
}

void media_report(void)
{
    pthread_mutex_lock(&lock);
    LOG("at %d ms: decoded %u, shown %u, dropped %u, latest by %u ms, blocks without route %u\n", (int)m.clock_ms,
        m.decoded, m.shown, m.dropped, m.worst_ms, m.no_route);
    m.worst_ms = 0;
    pthread_mutex_unlock(&lock);
}
