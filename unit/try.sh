#!/bin/sh
# Green menu 2: runs MIBTube from the card for a minute, without installing. No sound, no touches: it opens the first
# card by itself. The unit's display settings are given back at the end.
. "${0%/*}/common.sh"
begin TRY
checks
export MIBTUBE_LOOK=1 MIBTUBE_CA=$HERE/ca.crt
say "Starting, the menu is back in a minute"
$HERE/mibtube 43 60 </dev/null >>$RESULT 2>&1
code=$?
[ $code = 0 ] || /eso/bin/apps/dmdt sb 0 </dev/null >>$RESULT 2>&1
sync
[ $code = 0 ] || fail "the program ended with code $code"
say "TRY: OK"
