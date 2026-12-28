#!/usr/bin/env bash
# Tests src/net.c on the PC: own authority and https server, both only for this run.      usage: net-test.sh FILE.mp4
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); work=$(mktemp -d); port=${PORT:-18443}
trap 'kill $server 2>/dev/null; rm -rf "$work"' EXIT; server=
bash "$here/tools/test-certificate.sh" "$work" localhost
python3 "$here/tools/test-server.py" "$(dirname "$1")" $port "$work/server.crt" "$work/server.key" & server=$!
gcc -g -O1 ${SAN:-} -Wall -Wextra -I"$here/src" "$here/tools/net-test.c" "$here/src/net.c" -o "$work/t" -lpthread
sleep .5; "$work/t" "$1" https://localhost:$port "$work/ca.crt"
[ -z "${PLAYER:-}" ] || CA=$work/ca.crt SAN="${SAN:-}" bash "$here/tools/media-test.sh" "https://localhost:$port/$(basename "$1")?$PLAYER"
