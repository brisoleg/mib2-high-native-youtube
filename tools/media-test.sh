#!/usr/bin/env bash
# Builds and runs media-test.c on the PC with its own FFmpeg (libav*-dev).   usage: media-test.sh FILE [no-route]
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
gcc -g -O1 ${SAN:-} -Wall -Wextra -I"$here/src" "$here/tools/media-test.c" "$here/src/media.c" "$here/src/net.c" -o "$work/t" \
    -lavformat -lavcodec -lswresample -lswscale -lavutil -lpthread
"$work/t" "$@"
