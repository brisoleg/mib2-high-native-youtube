#!/usr/bin/env bash
# Builds MIBTube with arm-none-eabi-gcc. The stub libraries are only for linking and never go to the unit: the
# firmware's libc.so.3 and libm.so.2 are used at run time. LVGL's source folder: $LVGL (see lvgl.sh).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); out=${1:-$here/build}; mkdir -p "$out"
. "$here/tools/lvgl.sh"; o=$HOME/mhi2/lvgl/unit
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
# -fno-short-enums: FFmpeg stores numbers in enum fields as int, and QNX's own libraries have int enums too
base=(-mfloat-abi=softfp -mfpu=neon -mcpu=cortex-a9 -marm -mno-unaligned-access -fno-short-enums -nostdlib)
. "$here/tools/stubs.sh"; . "$here/tools/ffmpeg.sh"
STUBS=$HOME/mhi2/ffmpeg/stubs; stubs_build "$STUBS" "${base[@]}"
ff=$HOME/mhi2/ffmpeg/unit; ffmpeg_build "$ff" "${base[@]}"; ff=$ff/o
flags=("${base[@]}" -ffreestanding -fno-builtin -O2 -ffunction-sections -fdata-sections -I"$here/src/libc" -I"$LVGL" -I"$LVGL/include"
       -I"$LVGL/include/lvgl" -I"$here/src" -DLV_CONF_INCLUDE_SIMPLE -DBUILD_TIME=$(date -u -d "$(date -u +%F)" +%s))
lvgl_build arm-none-eabi-gcc arm-none-eabi-ar "$o" "${flags[@]}"
libs=("$ff"/libavformat/libavformat.a "$ff"/libavcodec/libavcodec.a "$ff"/libswscale/libswscale.a
      "$ff"/libswresample/libswresample.a "$ff"/libavutil/libavutil.a)
program() {     # NAME SOURCE...
    local name=$1; shift
    arm-none-eabi-gcc "${flags[@]}" -I"$FFMPEG" -I"$ff" -Wall -Wextra -std=gnu11 -Wl,--gc-sections \
      -Wl,--dynamic-linker=/usr/lib/ldqnx.so.2,--hash-style=sysv,-z,max-page-size=4096,-e,_start,--no-enum-size-warning \
      -o "$work/$name" "$@" "$o/fonts.o" "$o/liblvgl.a" "${libs[@]}" "$STUBS/libm.so.2" "$STUBS/libc.so.3" -lgcc
    [ -z "${SYMBOLS:-}" ] || cp "$work/$name" "$SYMBOLS/$name.sym"      # to look up the address of a crash
    arm-none-eabi-strip -o "$out/$name" "$work/$name"; ls -l "$out/$name"
}
fix=$here/src/memalign.c        # not for stress-heap: heap-check.c has its own
program mibtube "$here"/src/{mibtube,ui,ui_player,ui_data,store,touch,play,library,sound,media,net,json,youtube,account,verify}.c "$fix"
if [ -n "${TESTS:-}" ]; then
    program decode-test "$here/tools/decode-test.c" "$fix"
    program malloc-test "$here/tools/malloc-test.c" "$fix"
    program stress-test "$here"/{tools/stress-test,src/media,src/net,src/json,src/youtube,src/account,src/store}.c "$fix"
    program stress-heap -Wl,--export-dynamic "$here"/{tools/stress-test,tools/heap-check,src/media,src/net,src/json,src/youtube,src/account,src/store}.c
fi
