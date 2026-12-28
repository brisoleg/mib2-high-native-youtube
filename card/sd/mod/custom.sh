#!/bin/sh
# For a M.I.B. card: its menu entry "custom script" runs this. Adds the page MIBTube to the green menu, nothing else.
echo "MIBTube: adding the page to the green menu"
N=; [ -d /mnt/app/eso/hmi/engdefs ] || N=/net/mmx
S=$N/fs/sda0/mibtube/mibtube.esd; D=$N/mnt/app/eso/hmi/engdefs
[ -f $S ] && [ -d $D ] || { echo "FAILED: no $S or no $D"; exit 1; }
mount -uw $N/mnt/app 2>/dev/null
if cp $S $D/mibtube.esd.new && mv -f $D/mibtube.esd.new $D/mibtube.esd; then echo "OK: leave the green menu, open it again, choose MIBTube"
else rm -f $D/mibtube.esd.new; echo "FAILED: the page was not copied"; fi
sync; mount -ur $N/mnt/app 2>/dev/null
exit 0
