#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
work=out/scene2b-work
mkdir -p "$work/proof"
blender/render.sh proof "${@:-330:630}" --samples 1 --percent 20
ffmpeg -v error -xerror -y -i out/hero.mp4 -framerate 30 -start_number 330 -i "$work/proof/%04d.png" \
    -filter_complex "[0:v]scale=384:216,setsar=1,format=yuv420p[intro];[1:v]setsar=1,format=yuv420p[flight];[intro][flight]concat=n=2:v=1:a=0[v]" \
    -map '[v]' -frames:v 630 -r 30 -c:v libx264 -crf 15 -pix_fmt yuv420p -an "$work/play.mp4"
python3 blender/review.py --preview
