#!/bin/sh
# One-step setup: ./setup.sh   (then flash, then install; ./setup.sh doctor if stuck)
set -e
cd "$(dirname "$0")"
if [ "${1:-}" = uninstall ]; then exec python3 host/install.py --remove; fi
if [ "${1:-}" = doctor ]; then
  py=.venv/bin/python; [ -x $py ] || py=python3
  exec $py host/doctor.py
fi
[ -x .venv/bin/python ] || python3 -m venv .venv
.venv/bin/python -m pip --version >/dev/null 2>&1 || .venv/bin/python -m ensurepip >/dev/null
.venv/bin/python -m pip install -q -r requirements.txt
if [ -d /usr/share/omarchy/themes ]; then python3 tools/crop_art.py; fi
.venv/bin/python tools/make_assets.py
case "${1:-}" in
  flash) systemctl --user stop nib 2>/dev/null || true; .venv/bin/pio run -t upload ;;
  install) .venv/bin/python host/install.py ;;
  "") .venv/bin/pio run; echo "Built. Next: ./setup.sh flash" ;;
  *) echo "usage: ./setup.sh [flash|install|doctor|uninstall]"; exit 2 ;;
esac
