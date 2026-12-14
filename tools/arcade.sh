#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
"${CC:-cc}" -std=c11 -O2 -Wall -Wextra -Werror -Imain -Icomponents/bsp/src tools/arcade.c \
    main/{game,menu_motion,paint,flight,scene,terrain,grove,airframe,sprites,valley,sound}.c \
    components/bsp/src/bsp_display_rounding.c -o build/arcade
raw=(-f rawvideo -pix_fmt rgb565le -s 320x240 -framerate 25 -i -)
if [ "${1:-}" = screens ]; then
    build/arcade screens | ffmpeg -loglevel error -y "${raw[@]}" -vf scale=640:480:flags=neighbor build/game-%02d.png
elif [ "${1:-}" = intro ] || [ "${1:-}" = skip ] || [ "${1:-}" = motion ]; then
    build/arcade "$1" | ffmpeg -loglevel error -y "${raw[@]}" -vf scale=640:480:flags=neighbor \
        -c:v libx264 -preset fast -crf 15 -tune animation -pix_fmt yuv420p -movflags +faststart "build/$1.mp4"
else
    build/arcade build/game.pcm | ffmpeg -loglevel error -y "${raw[@]}" \
        -vf scale=960:720:flags=neighbor -c:v libx264 -preset fast -crf 15 -tune animation -pix_fmt yuv420p build/run.mp4
    ffmpeg -loglevel error -y -i build/run.mp4 -f s16le -ar 16000 -ac 1 -i build/game.pcm \
        -c:v copy -c:a aac -b:a 80k -movflags +faststart build/rotor-meadow.mp4
fi
