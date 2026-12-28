# Shared by the scripts of the green menu page (mibtube.esd). They run from the card: /fs/sda0/mibtube.
PATH=/proc/boot:/bin:/usr/bin:/usr/sbin:/sbin:/mnt/app/armle/bin:/mnt/app/armle/usr/bin:$PATH; export PATH
unset LD_PRELOAD
HERE=$(cd "${0%/*}" && pwd); CARD=${HERE%/mibtube}
APP=/mnt/app; LSD=$APP/eso/hmi/lsd; SH=$LSD/lsd.sh; BACKUP=$LSD/lsd.sh.before_MIBTube; NEW=$LSD/lsd.sh.mibtube_new
DIR=$APP/eso/mibtube; STATE=/mnt/ota/mibtube; ESD=$APP/eso/hmi/engdefs/mibtube.esd
FILES="mibtube start.sh guard.sh tile.png ca.crt MIBTubeMenu.jar files.txt"
MARK='# mibtube'
LINE="if [ -f $DIR/guard.sh ]; then BOOTCLASSPATH=\"\$BOOTCLASSPATH\$(LD_PRELOAD= /bin/sh $DIR/guard.sh \"\$RUN_MODE\")\"; fi $MARK"
JXE_SIZE=55840541; HMI=H29.319.75       # P4521: the tile replaces one class of exactly this HMI
RESULT=/dev/null; WRITABLE=

say() { echo "$*"; echo "$*" >>$RESULT; }
fail() { say "FAILED: $*"; [ -z "$WRITABLE" ] || { rm -f $NEW; sync; mount -ur $APP 2>/dev/null; }; say "$NAME: NOT DONE"; exit 1; }
size() { wc -c <"$1" | awk '{ print $1 }'; }
room() { df -k $1 2>/dev/null | awk '/^\/dev/ { print $4; exit }'; }
same() { awk 'NR == FNR { a[FNR] = $0; n = FNR; next } { if (a[FNR] != $0) d = 1; m = FNR } END { exit (d || m != n) ? 1 : 0 }' "$1" "$2"; }
# lsd.sh $1 without our line -> $2
without() { awk -v m="$MARK" '{ t = $0; if (substr(t, length(t) - length(m) + 1) == m) next; print }' "$1" >"$2"; }
libraries() {
    export LD_LIBRARY_PATH=/eso/lib:/lib:/usr/lib:$APP/armle/lib:$APP/armle/usr/lib:$APP/root/lib-target
    export IPL_CONFIG_DIR=/etc/eso/production
}
# the green menu finds the card read-only; without a writable card there is only the screen
begin() {
    NAME=$1
    mount -uw $CARD 2>/dev/null; mkdir -p $HERE/logs 2>/dev/null
    RESULT=$HERE/logs/$1.txt
    { echo "MIBTube $1, $(date)" >$RESULT; } 2>/dev/null || { echo "note: the card cannot be written, no log"; RESULT=/dev/null; }
}
train() { for f in /net/rcc/dev/shmem/version.txt /dev/shmem/version.txt; do [ -r $f ] && grep "Current train" $f && return; done 2>/dev/null; echo "not readable"; }

# Everything that has to be true before anything is written. Writes nothing itself.
checks() {
    say "Train: $(train)"
    say "HMI: $(grep '^HMI' /ifs/version_info.txt)"
    [ -f /ifs/lsd.jxe ] || fail "no /ifs/lsd.jxe: this is not a VW unit of this kind"
    [ "$(size /ifs/lsd.jxe)" = $JXE_SIZE ] && grep -q "^HMI = $HMI" /ifs/version_info.txt ||
        fail "another firmware. MIBTube is made for MHI2_ER_VWG13_P4521 only"
    [ -f $SH ] && grep -q '^\$J9 ' $SH && grep -q 'Xbootclasspath/a:/ifs/lsd.jxe' $SH || fail "unknown lsd.sh"
    if grep -q 'MibSettings.jar\|pmcp-ui.jar\|settings-v2\|cpmap-settings' $SH; then fail "another mod in lsd.sh replaces the same factory class"; fi
    for f in $(sed -n 's/.*Xbootclasspath\/p:\([^" ;]*\).*/\1/p' $SH | grep -v MIBTubeMenu); do say "note: another mod is loaded: $f"; done
    for f in $LSD/jars/*.jar; do
        case $f in */MIBTubeMenu.jar) continue ;; esac
        # awk, not grep: the unit's grep stops at the first zero byte of a jar and never finds the name
        if awk '/mib\/view\/internal\/AbstractViewHandler.class/ { n = 1 } END { exit !n }' $f 2>/dev/null; then fail "$f replaces the same factory class"; fi
    done
    for f in /eso/bin/apps/dmdt /eso/lib/libdisplayinit.so; do [ -f $f ] || fail "no $f"; done
    [ -d /mnt/ota ] || fail "no /mnt/ota"
    r=$(room $APP); say "Free: $APP ${r:-?} KB, /mnt/ota $(room /mnt/ota) KB"
    [ "${r:-0}" -gt 30000 ] || fail "less than 30 MB free on $APP"
    libraries
    $HERE/mibtube verify $HERE/files.txt >>$RESULT 2>&1 || fail "the files on the card are damaged or incomplete, copy them again"
    say "Card: all files are whole"
    if grep -q "$MARK" $SH; then say "MIBTube is installed, failed starts counted: $(cat $STATE/starts 2>/dev/null || echo 0)"
    else say "MIBTube is not installed"; fi
}
