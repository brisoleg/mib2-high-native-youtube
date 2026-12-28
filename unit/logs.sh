#!/bin/sh
# Green menu 4: takes our own logs to the card, for a report.
. "${0%/*}/common.sh"
begin LOGS
T=$HERE/logs/unit; mkdir -p $T || fail "the card cannot be written"
say "Train: $(train)"; say "$(grep '^HMI' /ifs/version_info.txt)"
say "Memory: $(pidin info | grep FreeMem)"
say "Free: $APP $(room $APP) KB, /mnt/ota $(room /mnt/ota) KB"
grep -n "$MARK" $SH >>$RESULT; ls -l $DIR $STATE >>$RESULT 2>&1
cp /tmp/mibtube*.log $STATE/* $T/ 2>/dev/null
# a crash dump is the whole memory of the program: never while somebody is signed in, the key of the account is in it
if [ -f $STATE/data/account.txt ]; then say "Crash dumps: left out, an account is signed in"
else for f in $(ls -t /mnt/ota/system/core/mibtube* 2>/dev/null | head -1); do cp $f $T/ && say "Crash dump: ${f##*/}"; done; fi
sync
say "LOGS: OK. They are in mibtube/logs on the card"
sync
