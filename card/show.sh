# Runs inside the unit without the tile. usage: ksh show.sh [seconds]
M=${0%/*}; . $M/env.sh
$M/mibtube 43 ${1:-0}; code=$?; echo "mibtube exit code $code"
[ $code = 0 ] || dm sb 0    # after a crash: main display -> previous context
