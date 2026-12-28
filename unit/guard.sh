#!/bin/sh
# Called by lsd.sh, the start of the HMI, with its RUN_MODE: prints the option that adds the MIBTube tile, or nothing.
# Each start with the tile is counted; the HMI takes the count away after a minute of work (hmi/src/MenuHook.java).
# After three starts in a row that did not get that far, the unit starts with its factory menu again, for good
# (until the next install). Also nothing: during a software update, with a file OFF, or when counting is impossible.
# Only the shell's own commands here: this must not be able to hold up the start.
D=/mnt/app/eso/mibtube; C=/mnt/ota/mibtube/starts
[ "$1" != swdl ] && [ -f $D/MIBTubeMenu.jar ] && [ ! -f $D/OFF ] || exit 0
n=0; if [ -f $C ]; then read n <$C; fi
case "$n" in 0|1|2) ;; '') n=0 ;; *) exit 0 ;; esac
n=$((n + 1)); m=
echo $n 2>/dev/null >$C || exit 0
read m <$C
[ "$m" = $n ] || exit 0
echo " -Xbootclasspath/p:$D/MIBTubeMenu.jar"
