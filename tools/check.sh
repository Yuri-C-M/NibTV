#!/bin/sh
# Everything that can be checked without the board.
set -e
cd "$(dirname "$0")/.."
py=python3
[ -x .venv/bin/python ] && py=.venv/bin/python
$py -m unittest discover -q tests
[ -f src/art_index.h ] || .venv/bin/python tools/make_assets.py
d=$(mktemp -d)
g++ -std=gnu++17 -O1 -Wall -Wextra -Werror -Isrc tools/sim.cpp -o "$d/sim"
"$d/sim" art.bin "$d"
g++ -std=gnu++17 -O1 -Wall -Wextra -Werror -Isrc tests/test_ui.cpp -o "$d/ui"
"$d/ui"
rm -rf "$d"
echo "tests pass, screens render, no compiler warnings"
