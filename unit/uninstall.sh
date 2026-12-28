#!/bin/sh
# Green menu 5: takes everything out again. Only our line leaves lsd.sh, so other mods stay.
. "${0%/*}/common.sh"
begin UNINSTALL
[ -f $SH ] || fail "no lsd.sh"
mount -uw $APP || fail "$APP stays read-only"
WRITABLE=1
if grep -q "$MARK" $SH; then
    without $SH $NEW && grep -q '^\$J9 ' $NEW || fail "new lsd.sh"
    [ $(($(wc -l <$SH) - $(wc -l <$NEW))) -eq 1 ] || fail "more than our line would go; lsd.sh is not changed"
    if [ -f $BACKUP ] && same $BACKUP $NEW; then cp -p $BACKUP $NEW && same $BACKUP $NEW || fail "copy of the old lsd.sh"; what="the original again"
    else what="our line is out, other changes stay"; fi
    chmod 755 $NEW; sync
    mv -f $NEW $SH || fail "lsd.sh not replaced"
    say "lsd.sh: $what"
else
    say "lsd.sh: has no MIBTube line"
fi
sync
rm -rf $DIR $STATE; rm -f $BACKUP $LSD/jars/MIBTubeMenu.jar; [ ! -d $LSD/mibtube ] || rm -rf $LSD/mibtube
say "Program: removed"
sync; mount -ur $APP 2>/dev/null
say "UNINSTALL: OK. Restart the unit: hold the power button for 10 seconds"
say "This page stays in the green menu (one file: mibtube.esd)"
sync
