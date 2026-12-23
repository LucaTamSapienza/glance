#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
export TMPDIR="$PWD/out/" PYTHONDONTWRITEBYTECODE=1
python_bin="${BLENDER_PYTHON:-/Applications/Blender.app/Contents/Resources/4.4/python/bin/python3.11}"
status=0
for film in "$@"; do
    echo "$film"
    "$python_bin" tools/check_film.py "$film" || status=1
done
exit "$status"
