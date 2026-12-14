#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -O3 -Imain tools/preview.c main/{flight,scene,terrain,airframe,grove}.c -o build/preview
if [[ $# == 0 ]]; then
  build/preview | ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb565le -s 320x240 -framerate 30 -i - -vf scale=1280:960:flags=neighbor -c:v libx264 -preset fast -crf 14 -tune animation -pix_fmt yuv420p -movflags +faststart build/meadow.mp4
else
  for t in "$@"; do
    build/preview "$t" 1 | ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb565le -s 320x240 -i - -vf scale=640:480:flags=neighbor -frames:v 1 "build/shot-$t.png"
  done
fi
