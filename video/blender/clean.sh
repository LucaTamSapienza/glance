#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
blender/render.sh bands 142:167 172:330 >>out/scene2b-work/bands.log 2>&1
"${BLENDER_PYTHON:-/Applications/Blender.app/Contents/Resources/4.4/python/bin/python3.11}" blender/borders.py
