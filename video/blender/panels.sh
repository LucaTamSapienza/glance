#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
if [ "$#" -eq 0 ]; then set -- 717 765 867 969 1029 1077 1125 1194 1260; fi
exec blender/render.sh panels "$@"
