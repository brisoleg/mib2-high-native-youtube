# Runs inside the unit: . /path/to/mibtube/env.sh
export LD_LIBRARY_PATH=/eso/lib:/lib:/usr/lib:/mnt/app/armle/lib:/mnt/app/armle/usr/lib
export IPL_CONFIG_DIR=/etc/eso/production
dm() { /eso/bin/apps/dmdt "$@" </dev/null; }
