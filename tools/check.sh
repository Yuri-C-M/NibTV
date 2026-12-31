#!/bin/sh
# Everything that can be checked without the board.
set -e
cd "$(dirname "$0")/.."
py=python3
[ -x .venv/bin/python ] && py=.venv/bin/python
[ -f src/art_index.h ] || .venv/bin/python tools/make_assets.py
json=.pio/libdeps/nmtv/ArduinoJson/src
if [ ! -d $json ]; then
  pio=.venv/bin/pio; [ -x $pio ] || pio=pio
  $pio pkg install -e nmtv
fi
d=$(mktemp -d)
# the board's message parser, with memory and undefined-behaviour checkers
g++ -std=gnu++17 -g -O1 -Wall -Wextra -Werror -Wno-maybe-uninitialized -fsanitize=address,undefined -fno-sanitize-recover -Isrc -isystem $json \
  tests/test_update.cpp -o "$d/update"
NIB_UPDATE_BIN="$d/update" $py -m unittest discover -q tests
g++ -std=gnu++17 -O1 -Wall -Wextra -Werror -Isrc tools/sim.cpp -o "$d/sim"
"$d/sim" art.bin "$d"
g++ -std=gnu++17 -O1 -Wall -Wextra -Werror -Wno-maybe-uninitialized -Isrc -isystem $json tests/test_ui.cpp -o "$d/ui"
"$d/ui"
rm -rf "$d"
echo "tests pass, screens render, no compiler warnings"
