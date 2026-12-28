#!/usr/bin/env bash
# Asks YouTube for real from the PC, with address checks.      usage: yt-test.sh WORDS OUT_DIR
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); . "$here/tools/lvgl.sh"; o=$HOME/mhi2/lvgl/host; work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
gcc -g -O1 ${SAN:--fsanitize=address,undefined} -Wall -Wextra -I"$LVGL" -I"$LVGL/include" -I"$LVGL/include/lvgl" -I"$here/src" \
    -DLV_CONF_INCLUDE_SIMPLE "$here/tools/yt-test.c" "$here"/src/{youtube,account,store,json,net}.c $o/liblvgl.a -lm -lpthread -o "$work/t"
# the worker lives as long as the program, and with it its connection and the thread libcurl looked the address up in
mkdir -p "$2"; TSAN_OPTIONS=report_thread_leaks=0 "$work/t" "$1" "$2"
