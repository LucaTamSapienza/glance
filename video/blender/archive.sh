#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
work=out/scene2b-work
mkdir -p "$work" out/scene2-work
# The first twenty-one frames are available to review while the rest of the same job runs.
blender/render.sh final 330:630:15 629 330:630 >>"$work/final.log" 2>&1
blender/encode.sh >"$work/encode.log" 2>&1
