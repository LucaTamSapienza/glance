#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
folder=out/film-frames
case "$1" in
  hero) start=0; count=330 ;;
  scene2) start=330; count=300 ;;
  closing)
    start=630
    count=660
    "${BLENDER_PYTHON:-/Applications/Blender.app/Contents/Resources/4.4/python/bin/python3.11}" blender/print_grade.py
    folder=out/launch/print
    ;;
  *) exit 2 ;;
esac
mkdir -p out/scene2-work
for ((i=start;i<start+count;i++)); do
    test -s "$(printf "$folder/%04d.png" "$i")" || { echo "Missing frame $i" >&2; exit 1; }
done
ffmpeg -nostdin -v error -xerror -y -framerate 30 -start_number "$start" -i "$folder/%04d.png" \
    -frames:v "$count" -an -vf "scale=in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p" \
    -c:v libx264 -preset slow -crf 14 -colorspace bt709 -color_primaries bt709 -color_trc bt709 \
    -movflags +faststart "out/scene2-work/$1.partial.mp4"
test "$(ffprobe -v error -select_streams v:0 -show_entries stream=nb_frames -of csv=p=0 "out/scene2-work/$1.partial.mp4")" = "$count"
mv "out/scene2-work/$1.partial.mp4" "out/$1.mp4"
if [ "$1" = hero ]; then cp "$folder/0310.png" out/hero-logo.png; fi
