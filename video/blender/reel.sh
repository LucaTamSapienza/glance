#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
work=out/scene2b-work
blender/render.sh proof "${@:-630:1290}" --samples 1 --percent 25
ffmpeg -nostdin -v error -xerror -y -framerate 30 -start_number 630 -i "$work/proof/%04d.png" -frames:v 660 -an -c:v libx264 -crf 14 -pix_fmt yuv420p -movflags +faststart "$work/reel.mp4"
test "$(ffprobe -v error -select_streams v -show_entries stream=nb_frames -of csv=p=0 "$work/reel.mp4")" = 660
mv "$work/reel.mp4" out/play2.mp4
ffmpeg -nostdin -v error -xerror -y -i out/play2.mp4 -vf "select='eq(mod(n,15),0)+eq(mod(n,15),8)',scale=400:225:flags=lanczos,tile=3x4:padding=2:color=0x203042" -fps_mode passthrough -pix_fmt yuvj444p -q:v 2 "$work/reel-%02d.jpg"

blender/inspect.sh out/play2.mp4
