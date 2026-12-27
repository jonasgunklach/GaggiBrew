#!/bin/sh
# Prepares a fresh copy on a Mac: Python tools, and the Gaggia's own firmware (only needed for tests).
# Needs: Xcode command line tools (xcode-select --install) and Python 3.11 or newer (python.org or Homebrew).
set -e
cd "$(dirname "$0")"
if [ ! -x .venv/bin/pio ]; then
  python=
  for p in python3.13 python3.12 python3.11 python3 /opt/homebrew/bin/python3 "$(command -v uv >/dev/null && uv python find '>=3.11' 2>/dev/null || true)"; do
    if [ -n "$p" ] && "$p" -c 'import sys; sys.exit(sys.version_info < (3, 11))' 2>/dev/null; then python=$p; break; fi
  done
  if [ -z "$python" ]; then
    echo "Python 3.11 or newer is missing. Install it from https://www.python.org/downloads/ and run this again." >&2
    exit 1
  fi
  "$python" -m venv --clear .venv
fi
.venv/bin/pip install -q -r requirements.txt
if [ ! -d firmware-gen2 ]; then
  git clone -q --branch release/stm32-blackpill https://github.com/Zer0-bit/gaggiuino.git firmware-gen2
  git -C firmware-gen2 checkout -q -b custom bddc57a
  git -C firmware-gen2 apply ../tools/firmware-gen2.patch
fi
.venv/bin/pio pkg install -d firmware-gen2 -e all-pcb-forced-predictive-stlink
.venv/bin/pio run -d round-display
echo "Ready. Flash the display: .venv/bin/pio run -d round-display -t upload"
