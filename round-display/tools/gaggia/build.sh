#!/bin/sh
# Build the machine's firmware for this computer: build.sh OUT_DIR
set -e
here=$(cd "$(dirname "$0")" && pwd); fw=$here/../../../firmware-gen2; out=$1
libs=$fw/.pio/libdeps/all-pcb-forced-predictive-stlink
mkdir -p "$out"
python3 - "$fw/src/gaggiuino.ino" "$out/firmware.inc" <<'PY'
import re, sys
s = open(sys.argv[1]).read()
heads = re.findall(r"^((?:static |inline )*[A-Za-z_][\w:<>]* [&*]?\w+\([^;{}]*\))\s*\{", s, re.M)
heads = [h for h in heads if not re.search(r"\b(setup|loop)\(", h)]
mark = '#include "gaggiuino.h"\n'
s = s.replace(mark, mark + "".join(h + ";\n" for h in heads) + f'#line {s[:s.index(mark)].count(chr(10)) + 2} "gaggiuino.ino"\n', 1)
open(sys.argv[2], "w").write(s)
PY
# Chars are unsigned on the machine's processor; the firmware relies on it.
flags="-std=gnu++17 -O1 -g -w -funsigned-char -DSINGLE_BOARD -DFORCE_PREDICTIVE_SCALES=1 -DBEAUTIFY_GRAPH -DAUTO_VERSION=\"test\" -DARDUINO=200 -Wl,-undefined,dynamic_lookup"
c++ $flags -I"$here" -I"$out" -I"$here/shim" -I"$fw/src" -I"$fw/lib/Common" -I"$libs/SimpleKalmanFilter/src" -I"$libs/Easy Nextion Library/src" \
  "$here/gaggia.cpp" "$fw"/src/lcd/nextion.cpp "$fw"/src/eeprom_data/eeprom_data.cpp "$fw"/src/functional/*.cpp \
  "$fw"/src/peripherals/pump.cpp "$fw"/src/peripherals/pressure_sensor.cpp \
  "$fw"/lib/Common/measurements.cpp "$fw"/lib/Common/profiling_phases.cpp "$fw"/lib/Common/utils.cpp \
  "$libs"/SimpleKalmanFilter/src/*.cpp "$libs/Easy Nextion Library/src/"*.cpp -o "$out/gaggia"
