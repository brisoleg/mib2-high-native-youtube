# Sourced by build.sh: builds the part of FFmpeg that MIBTube uses (MP4, H.264, AAC), once. LGPL 2.1, no GPL parts.
# The source is ffmpeg-9.1.tar.xz from ffmpeg.org, unpacked; its folder: $FFMPEG.
# $STUBS: the folder made by stubs_build.      ffmpeg_build OUT_DIR FLAGS...
FFMPEG=${FFMPEG:-$HOME/mhi2/ffmpeg/ffmpeg-9.1}
ffmpeg_build() {
    local out=$1; shift; mkdir -p "$out"
    local key; key=$( { echo "$*"; cat "$here/tools/ffmpeg.sh" "$here/tools/ffmpeg-align.patch" "$FFMPEG/RELEASE"; find "$here/src/libc" -type f | sort | xargs -d '\n' cat; } | sha256sum)
    [ "$(cat "$out/key" 2>/dev/null)" != "$key" ] || return 0
    patch -d "$FFMPEG" -p1 -R -s -f --dry-run <"$here/tools/ffmpeg-align.patch" >/dev/null 2>&1 ||
        patch -d "$FFMPEG" -p1 -N -s <"$here/tools/ffmpeg-align.patch" || { echo "ffmpeg-align.patch does not fit"; exit 1; }
    rm -rf "$out/o"; mkdir -p "$out/o"; cp -r "$here/src/libc" "$out/o/libc"      # a path without spaces
    ( cd "$out/o"
      "$FFMPEG/configure" --enable-cross-compile --cross-prefix=arm-none-eabi- --arch=arm --cpu=cortex-a9 --target-os=none \
        --enable-neon --disable-fast-unaligned --enable-pthreads --disable-autodetect --disable-runtime-cpudetect --disable-programs --disable-doc --disable-everything \
        --disable-avdevice --disable-avfilter --disable-network --disable-debug --disable-iconv --enable-static --disable-shared \
        --enable-demuxer=mov,mpegts,aac --enable-decoder=h264,aac --enable-parser=h264,aac --enable-swscale --enable-swresample \
        --extra-cflags="$* -I$out/o/libc" --extra-ldflags="-nostdlib" --extra-libs="$STUBS/libc.so.3 $STUBS/libm.so.2 -lgcc" >"$out/configure.txt" 2>&1 ||
        { tail -20 "$out/configure.txt"; tail -30 ffbuild/config.log; exit 1; }
      sed -i -E 's/^(#define HAVE_(MMAP|MPROTECT|SYSCONF|ISATTY|SCHED_GETAFFINITY|SYSCTL|GETRUSAGE)) 1/\1 0/' config.h     # no headers for these
      make -j"$(nproc)" >"$out/make.txt" 2>&1 || { grep -m30 -E 'error|Error' "$out/make.txt"; exit 1; } )
    echo "$key" > "$out/key"
}
