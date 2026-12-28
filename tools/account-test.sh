#!/usr/bin/env bash
# Tests the sign-in against a stand-in for YouTube, with address checks.      usage: account-test.sh
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); . "$here/tools/lvgl.sh"; o=$HOME/mhi2/lvgl/host; w=$(mktemp -d); port=${PORT:-18453}; server=
trap 'kill $server 2>/dev/null; rm -rf "$w"' EXIT
bash "$here/tools/test-certificate.sh" "$w" localhost; mkdir "$w/d"; echo x > "$w/d/plan"
python3 "$here/tools/account-server.py" "$w/d" $port "$w/server.crt" "$w/server.key" & server=$!
gcc -g -O1 ${SAN:--fsanitize=address,undefined} -Wall -Wextra -I"$LVGL" -I"$LVGL/include" -I"$LVGL/include/lvgl" -I"$here/src" -DLV_CONF_INCLUDE_SIMPLE \
    -DACCOUNT_SITE="\"https://localhost:$port\"" -DACCOUNT_REVOKE="\"https://localhost:$port/revoke\"" \
    "$here/tools/account-test.c" "$here"/src/{youtube,account,store,json,net}.c $o/liblvgl.a -lm -lpthread -o "$w/t"
bad=0; "$w/t" "$w/d" "$w/ca.crt" 2>&1 | tee "$w/log" || true; "$w/t" "$w/d" "$w/ca.crt" again 2>&1 | tee -a "$w/log" || true
[ "$(grep -c '^ALL OK' "$w/log")" = 2 ] || bad=1
if grep SECRET "$w/log"; then echo "FAIL  a secret is in the log"; bad=1; else echo "ok    no secret in the log"; fi
if grep -q stolen "$w/d/requests"; then echo "FAIL  the ticket went to another address"; bad=1; fi
exit $bad
