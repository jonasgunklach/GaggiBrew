#!/bin/sh
# Render the screens on this computer: tools/preview.sh -> preview.png
# Run "pio run" once first; it downloads LVGL.
set -e
cd "$(dirname "$0")/.."
root=$PWD; out=$root/.pio/preview; lv=$root/.pio/libdeps/demo/lvgl
mkdir -p "$out"; cd "$out"
flags="-O1 -DLV_CONF_INCLUDE_SIMPLE -I$root/include -I$root/src -I$lv -I$lv/src"
if [ ! -f liblvgl.a ] || [ "$root/include/lv_conf.h" -nt liblvgl.a ]; then
  rm -rf obj; mkdir obj
  find "$lv/src" -name '*.c' | (cd obj && xargs -P 6 -n 20 cc $flags -w -c)
  ar rcs liblvgl.a obj/*.o
fi
cc $flags -Wall -g -fsanitize=address "$root/tools/preview.c" "$root"/src/ui/*.c "$root/src/demo_source.c" "$root/src/settings.c" "$root/src/idle.c" "$root/src/shots.c" liblvgl.a -lm -o preview
rm -f frame*.raw
./preview
"$root/../.venv/bin/python" - "$root/preview.png" <<'PY'
import sys
from PIL import Image, ImageDraw
N = 466
import glob
frames, COLS, G = sorted(glob.glob("frame*.raw")), 5, 24
sheet = Image.new("RGB", (COLS * (N + G) + G, -(-len(frames) // COLS) * (N + G) + G), (70, 70, 74))
mask = Image.new("L", (N, N)); ImageDraw.Draw(mask).ellipse((0, 0, N - 1, N - 1), fill=255)
for i, name in enumerate(frames):
    d = open(name, "rb").read()
    px = bytearray()
    for k in range(0, len(d), 2):
        v = d[k + 1] << 8 | d[k]
        px += bytes(((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
    sheet.paste(Image.frombytes("RGB", (N, N), bytes(px)), (G + i % COLS * (N + G), G + i // COLS * (N + G)), mask)
sheet.save(sys.argv[1])
PY
