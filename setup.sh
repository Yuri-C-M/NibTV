#!/bin/sh
# One-step setup: ./setup.sh   (then ./setup.sh flash, then ./setup.sh install)
set -e
cd "$(dirname "$0")"
[ -x .venv/bin/python ] || python3 -m venv .venv
.venv/bin/python -m pip --version >/dev/null 2>&1 || .venv/bin/python -m ensurepip -q
.venv/bin/python -m pip install -q -r requirements.txt
if [ -d /usr/share/omarchy/themes ]; then python3 tools/crop_art.py; fi
.venv/bin/python tools/make_assets.py
case "${1:-}" in
  flash) systemctl --user stop nib 2>/dev/null || true; .venv/bin/pio run -t upload ;;
  install) .venv/bin/python host/install.py ;;
  "") .venv/bin/pio run; echo "Built. Next: ./setup.sh flash" ;;
  *) echo "usage: ./setup.sh [flash|install]"; exit 2 ;;
esac
