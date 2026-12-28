#!/bin/sh
# Green menu 3: adds the MIBTube tile and program. Rule: check -> back up -> write -> read back; the one changed factory
# file, lsd.sh, comes last and in one step. The scheme is from mib2h-settings (GPL-3.0).
. "${0%/*}/common.sh"
begin INSTALL
checks
if grep -q 'jars/MIBTubeMenu.jar' $SH; then fail "an older MIBTube is installed, remove it first"; fi
mount -uw $APP || fail "$APP stays read-only"
WRITABLE=1
mkdir -p $DIR $STATE || fail "folders"
{ echo test >$STATE/test && read t <$STATE/test && [ "$t" = test ] && rm -f $STATE/test; } 2>/dev/null || fail "$STATE cannot be written"
for f in $FILES; do
    cp $HERE/$f $DIR/$f.new && chmod 755 $DIR/$f.new && mv -f $DIR/$f.new $DIR/$f || fail "copy of $f"
done
sync
$DIR/mibtube verify $DIR/files.txt >>$RESULT 2>&1 || fail "the copy on the unit is damaged"
say "Program: copied and checked"
rm -f $STATE/starts $DIR/OFF
if grep -q "$MARK" $SH; then
    say "lsd.sh: already has the line"
else
    cp -p $SH $BACKUP && same $SH $BACKUP || fail "backup of lsd.sh"
    cp $SH $HERE/logs/lsd.sh.before 2>/dev/null
    awk -v l="$LINE" '/^\$J9 / && !d { print l; d = 1 } { print }' $SH >$NEW || fail "new lsd.sh"
    # the new file must be the old one plus exactly our line
    awk -v l="$LINE" 'NR == FNR { a[FNR] = $0; n = FNR; next } $0 == l { c++; next } { if (a[++k] != $0) b = 1 } END { exit (b || k != n || c != 1) ? 1 : 0 }' $SH $NEW || fail "check of the new lsd.sh"
    sh -n $NEW || fail "the new lsd.sh has a syntax error"
    chmod 755 $NEW; sync
    mv -f $NEW $SH || fail "lsd.sh not replaced"
    say "lsd.sh: one line added, the old one is in $BACKUP"
fi
if [ -f $HERE/mibtube.esd ]; then cp $HERE/mibtube.esd $ESD.new && mv -f $ESD.new $ESD || say "note: the green menu page was not copied"; fi
sync; mount -ur $APP 2>/dev/null
say "INSTALL: OK. Restart the unit: hold the power button for 10 seconds"
sync
