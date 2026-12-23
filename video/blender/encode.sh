#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
work=out/scene2b-work
# The opening is approved. Preserve its exact bitstream across subsequent cuts.
test -s out/hero.mp4
blender/part.sh scene2
printf "file 'hero.mp4'\nfile 'scene2.mp4'\n" > out/segment-list.txt
ffmpeg -nostdin -xerror -v error -y -f concat -safe 1 -i out/segment-list.txt -c copy -movflags +faststart "$work/film-so-far.mp4"
mv "$work/film-so-far.mp4" out/film-so-far.mp4
python3 blender/review.py

blender/inspect.sh out/hero.mp4 out/scene2.mp4 out/film-so-far.mp4
