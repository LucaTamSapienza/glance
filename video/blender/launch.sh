#!/bin/bash
# Finish the 43-second release from the approved first two scenes and frames 630–1289.
set -eu
cd "$(dirname "$0")/.."
work=out/launch
mkdir -p "$work"
export TMPDIR="$PWD/$work/" PYTHONDONTWRITEBYTECODE=1
python_bin="${BLENDER_PYTHON:-/Applications/Blender.app/Contents/Resources/4.4/python/bin/python3.11}"
test -s out/film-so-far.mp4
blender/part.sh closing
printf "file '../film-so-far.mp4'\nfile '../closing.mp4'\n" > "$work/segments.txt"
ffmpeg -nostdin -xerror -v error -y -f concat -safe 0 -i "$work/segments.txt" \
    -map 0:v:0 -c:v copy -movflags +faststart -metadata title="glance — Give your agent a memory." \
    "$work/glance-silent.mp4"
"$python_bin" tools/mix_audio.py "$work/glance-silent.mp4" "$work/glance.mp4"
blender/inspect.sh out/closing.mp4 "$work/glance-silent.mp4" "$work/glance.mp4"
"$python_bin" tools/check_launch.py "$work"
mv "$work/glance-silent.mp4" out/glance-silent.mp4
mv "$work/glance.mp4" out/glance.mp4
cp out/film-frames/0310.png out/glance-cover.png
