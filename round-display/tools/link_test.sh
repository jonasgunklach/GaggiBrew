#!/bin/sh
# The display against the machine's real firmware, both on this computer: tools/link_test.sh
# Run tools/preview.sh once first; it compiles the drawing library. Takes about a minute.
set -e
cd "$(dirname "$0")/.."
root=$PWD; out=$root/.pio/link; lv=$root/.pio/libdeps/demo/lvgl
tools/gaggia/build.sh "$out"
cc -O1 -g -Wall -DLV_CONF_INCLUDE_SIMPLE -Iinclude -Isrc -I"$lv" -I"$lv/src" tools/gaggia/test.c src/ui/*.c src/link/*.c \
  src/source.c src/demo_source.c src/settings.c src/idle.c src/shots.c .pio/preview/liblvgl.a -lm -o "$out/test"
mkdir -p "$out/1" "$out/2" "$out/3"; rm -f "$out"/[123]/*
trap 'pkill -f "$out/gaggia" || true' EXIT
(cd "$out/1" && ../test "$out/gaggia" shared 1) & first=$!
(cd "$out/2" && ../test "$out/gaggia" shared 2) & second=$!
(cd "$out/3" && ../test "$out/gaggia" shared 3) & third=$!
failed=0
for part in $first $second $third; do wait $part || failed=1; done
[ $failed = 0 ] || { echo "LINK TESTS FAILED"; exit 1; }
echo "all link tests ok"
