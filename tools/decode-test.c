/*
 * Decodes a whole MP4 as fast as it can and prints a checksum of its pictures and the speed. The same file must give
 * the same checksum on the unit and on the PC: that proves the NEON code. Built by TESTS=1 build.sh, and on the PC by
 *   gcc -DPC tools/decode-test.c -lavformat -lavcodec -lswresample -lavutil
 * With a second argument (a decoder: aac, aac_fixed) it measures the sound instead: decoding and going to 48 kHz.
 */
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#define SAY(...) do { char l_[200]; int n_ = snprintf(l_, sizeof l_, __VA_ARGS__); n_ = write(1, l_, n_); (void)n_; } while (0)

static int file_read(void *fd, uint8_t *to, int size)
{
    int n = read((int)(intptr_t)fd, to, size);
    return n > 0 ? n : AVERROR_EOF;
}
static int64_t file_seek(void *fd, int64_t to, int whence)
{
    return whence & AVSEEK_SIZE ? -1 : lseek((int)(intptr_t)fd, to, whence & 3);
}
static unsigned ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000 + t.tv_nsec / 1000000; }

static int sound(AVFormatContext *file, const char *name)
{
    int index = av_find_best_stream(file, AVMEDIA_TYPE_AUDIO, -1, -1, 0, 0);
    const AVCodec *decoder = avcodec_find_decoder_by_name(name);
    if (index < 0 || !decoder) { SAY("no %s\n", name); return 1; }
    AVCodecContext *c = avcodec_alloc_context3(decoder);
    avcodec_parameters_to_context(c, file->streams[index]->codecpar);
    avcodec_open2(c, decoder, 0);
    AVPacket *p = av_packet_alloc();
    AVFrame *f = av_frame_alloc();
    SwrContext *convert = 0;
    AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
    static int16_t out[8192 * 2];
    unsigned decoding = 0, converting = 0, samples = 0, t = ms();
    while (av_read_frame(file, p) >= 0) {
        if (p->stream_index == index) {
            t = ms(); avcodec_send_packet(c, p);
            int got = !avcodec_receive_frame(c, f);
            decoding += ms() - t;
            if (got) {
                if (!convert) {
                    swr_alloc_set_opts2(&convert, &stereo, AV_SAMPLE_FMT_S16, 48000, &f->ch_layout, f->format, f->sample_rate, 0, 0);
                    av_opt_set_int(convert, "internal_sample_fmt", AV_SAMPLE_FMT_S16P, 0);
                    swr_init(convert);
                }
                t = ms(); samples += swr_convert(convert, (uint8_t *[]){(uint8_t *)out}, 8192, (const uint8_t *const *)f->extended_data, f->nb_samples);
                converting += ms() - t;
            }
        }
        av_packet_unref(p);
    }
    SAY("%s: %u ms of sound: decoding %u ms, converting %u ms\n", name, samples / 48, decoding, converting);
    return 0;
}

static int test(const char *path, const char *audio)
{
    int fd = open(path, O_RDONLY), index = -1, frames = 0;
    AVFormatContext *file = avformat_alloc_context();
    file->pb = avio_alloc_context(av_malloc(65536), 65536, 0, (void *)(intptr_t)fd, file_read, 0, file_seek);
    if (fd < 0 || avformat_open_input(&file, 0, 0, 0) < 0) { SAY("%s does not open\n", path); return 1; }
    if (audio) return sound(file, audio);
    for (unsigned i = 0; i < file->nb_streams; i++) if (file->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) index = i;
    const AVCodec *decoder = avcodec_find_decoder(AV_CODEC_ID_H264);
    AVCodecContext *c = avcodec_alloc_context3(decoder);
    avcodec_parameters_to_context(c, file->streams[index]->codecpar);
    c->thread_count = 3;
    if (avcodec_open2(c, decoder, 0) < 0) { SAY("no decoder\n"); return 1; }
    AVPacket *p = av_packet_alloc();
    AVFrame *f = av_frame_alloc();
    uint32_t a = 1, b = 0;                              /* like Adler-32, without the slow remainder at each byte */
    unsigned begun = ms();
    for (int end = 0; !end;) {
        end = av_read_frame(file, p) < 0;
        if (!end && p->stream_index != index) { av_packet_unref(p); continue; }
        avcodec_send_packet(c, end ? 0 : p);
        av_packet_unref(p);
        while (!avcodec_receive_frame(c, f)) {
            for (int k = 0; k < 3; k++)
                for (int y = 0; y < f->height >> !!k; y++)
                    for (int x = 0; x < f->width >> !!k; x++) { a += f->data[k][y * f->linesize[k] + x]; b += a; }
            if (++frames % 60 == 0) SAY("%d %08x%08x\n", frames, (unsigned)b, (unsigned)a);
            av_frame_unref(f);
        }
    }
    unsigned took = ms() - begun;
    SAY("end %d %08x%08x\n", frames, (unsigned)b, (unsigned)a);
    SAY("time: %d pictures in %u ms, %u per second\n", frames, took, frames * 1000u / (took ? took : 1));
    return 0;
}
#ifdef PC
int main(int n, char **v) { return n > 1 ? test(v[1], v[2]) : 1; }
#else
#include "start.h"
extern void _exit(int);
__attribute__((used)) void start_c(unsigned *sp) { start_libc(sp); _exit(test((char *)sp[2], sp[0] > 2 ? (char *)sp[3] : 0)); }
__attribute__((naked, used)) void _start(void) { __asm__("mov r0, sp\n bic sp, sp, #7\n bl start_c\n"); }
#endif
