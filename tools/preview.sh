#!/usr/bin/env bash
# Draws the screens on the PC: preview.sh OUT_DIR < script (see preview.c)
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); . "$here/tools/lvgl.sh"; o=$HOME/mhi2/lvgl/host
flags=(-O2 -g -I"$LVGL" -I"$LVGL/include" -I"$LVGL/include/lvgl" -I"$here/src" -DLV_CONF_INCLUDE_SIMPLE)
lvgl_build gcc ar $o "${flags[@]}"
gcc "${flags[@]}" -Wall -Wextra -Wno-unused-parameter -o $o/preview "$here/tools/preview.c" "$here"/src/{ui,ui_player,ui_data,youtube,account,store,json,net}.c $o/fonts.o $o/liblvgl.a -lm -lpthread
mkdir -p "$1"; exec $o/preview "$1"
