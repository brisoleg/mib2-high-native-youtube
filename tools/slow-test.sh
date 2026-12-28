#!/usr/bin/env bash
# A processor that manages about 8 pictures a second: how far does the picture fall behind?   usage: slow-test.sh FILE [MOST_MS]
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); most=${2:-3000}; work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
gcc -g -O1 ${SAN:-} -DSLOW_US=${SLOW_US:-120000} -Wall -Wextra -I"$here/src" "$here/tools/slow-test.c" "$here/src/media.c" "$here/src/net.c" \
    -o "$work/t" -lavformat -lavcodec -lswresample -lswscale -lavutil -lpthread
"$work/t" "$1" "$most" | tee "$work/log"
worst=$(sed -n 's/.*latest by \([0-9]*\) ms.*/\1/p' "$work/log" | sort -n | tail -1)
[ "$worst" -le "$most" ] && echo "ALL OK: at most $worst ms behind" || { echo "FAILED: $worst ms behind"; exit 1; }
