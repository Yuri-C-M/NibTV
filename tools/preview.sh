#!/bin/sh
# Render all screens on the computer into one sheet: preview.sh sheet.png
set -e
cd "$(dirname "$0")/.."
[ -f art.bin ] || .venv/bin/python tools/make_assets.py
d=$(mktemp -d)
g++ -O2 -Wall -Isrc tools/sim.cpp -o "$d/sim"
"$d/sim" art.bin "$d"
magick montage "$d"/*.ppm -tile 4x -geometry +6+6 -background '#555' "${1:-preview.png}"
rm -rf "$d"
