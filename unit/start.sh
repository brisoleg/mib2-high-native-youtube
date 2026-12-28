#!/bin/sh
# Started by the HMI (hmi/src/Native.java): runs MIBTube until it ends. The program itself takes the main display and
# gives it back; after a crash that is done here.
# The HMI's pipes are the program's 0 and 3: that is how it asks for the sound (src/play.c). They are named on the line
# of the program itself, because ksh closes a 3 opened by exec. Nothing else may write to the HMI.
# The last four logs are kept over a restart of the unit; unit/logs.sh takes them to the card.
export MIBTUBE_FOCUS=3
D=${0%/*}; L=/mnt/ota/mibtube; LOG=$L/log1.txt
free=$(df -k /mnt/ota 2>/dev/null | awk '/^\/dev/ { print $4; exit }')
if [ -d $L ] && [ "${free:-0}" -gt 30000 ]; then
    mv -f $L/log3.txt $L/log4.txt; mv -f $L/log2.txt $L/log3.txt; mv -f $L/log1.txt $L/log2.txt
    cp /tmp/mibtube-hmi.log $L/hmi.txt
    export MIBTUBE_DATA=$L/data         # stars, history, settings: a folder of its own, unit/logs.sh leaves it alone
else LOG=/tmp/mibtube.log; fi 2>/dev/null
export MIBTUBE_CA=$D/ca.crt     # the authorities https trusts
export LD_LIBRARY_PATH=/eso/lib:/lib:/usr/lib:/mnt/app/armle/lib:/mnt/app/armle/usr/lib:/mnt/app/root/lib-target
export IPL_CONFIG_DIR=/etc/eso/production
date >$LOG
$D/mibtube 43 0 3>&1 >>$LOG 2>&1
code=$?
echo "mibtube exit code $code" >>$LOG
[ $code = 0 ] || /eso/bin/apps/dmdt sb 0 </dev/null >>$LOG 2>&1
exit $code
