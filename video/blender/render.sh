#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
export TMPDIR="$PWD/out/" BLENDER_USER_CONFIG="$PWD/out/hero-work/config" XDG_CACHE_HOME="$PWD/out/hero-work/cache" PYTHONDONTWRITEBYTECODE=1
mkdir -p out/hero-work/{config,cache}
blender/curves.sh
exec "${BLENDER:-/Applications/Blender.app/Contents/MacOS/Blender}" -b --factory-startup --python-exit-code 1 --python blender/hero.py -- "$@"
