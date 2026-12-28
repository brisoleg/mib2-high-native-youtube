#!/usr/bin/env bash
# Makes test videos for the player: moving test picture with a clock; once a second the picture flashes white and a
# beep sounds at the same moment, so that picture and sound can be compared.   usage: sample-video.sh OUT_DIR
set -eu
out=${1:?}; mkdir -p "$out"
one() { # name, size, seconds, tone, H.264 profile
    ffmpeg -v error -y -f lavfi -i "testsrc2=size=$2:rate=30:duration=$3" \
        -f lavfi -i "aevalsrc='0.4*sin(2*PI*$4*t)*lt(mod(t,1),0.1)|0.4*sin(2*PI*$4*t)*lt(mod(t,1),0.1)':s=44100:d=$3" \
        -vf "drawbox=x=0:y=0:w=iw/4:h=ih/4:color=black:t=fill,drawbox=x=0:y=0:w=iw/4:h=ih/4:color=white:t=fill:enable='lt(mod(t,1),0.1)',format=yuv420p" \
        -c:v libx264 -profile:v "$5" -preset medium -crf 24 -g 60 -c:a aac -b:a 128k -movflags +faststart "$out/$1.mp4"
}
one test360 640x360 60 1000 main & one test720 1280x720 60 660 high & wait
ls -l "$out"
