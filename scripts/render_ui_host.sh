#!/usr/bin/env bash
# Render the real LVGL UI with an RGB565 partial framebuffer and synthetic touch.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$PWD"
LVGL="${LVGL_PATH:-$ROOT/.pio/libdeps/waveshare_s3_lcd35_v2/lvgl}"
[[ -f "$LVGL/lvgl.h" ]] || { echo "Run pio run first to obtain pinned LVGL."; exit 1; }
OUT="${1:-$ROOT/dist/ui}"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
export LVGL ROOT WORK
find "$LVGL/src" -name '*.c' -print0 | xargs -0 -P 4 -I '{}' bash -c '
 f="$1"; n="${f#"$LVGL/"}"; n="${n//\//_}";
 gcc -O1 -DLV_CONF_INCLUDE_SIMPLE -DDASHBOARDY_DEVICE_PSRAM_LVGL=1 -I"$ROOT/include" -I"$LVGL" -I"$LVGL/src" -c "$f" -o "$WORK/$n.o"
' _ '{}'
ar rcs "$WORK/liblvgl.a" "$WORK"/*.o
for f in src/fonts/*.c; do gcc -O1 -DLV_CONF_INCLUDE_SIMPLE -DDASHBOARDY_DEVICE_PSRAM_LVGL=1 -Iinclude -I"$LVGL" -c "$f" -o "$WORK/$(basename "$f").o"; done
g++ -O1 -std=c++17 -DLV_CONF_INCLUDE_SIMPLE -DDASHBOARDY_DEVICE_PSRAM_LVGL=1 -Iinclude -I"$LVGL" test/ui_render_host.cpp src/ui_kinetic.cpp "$WORK"/dash*.o "$WORK/liblvgl.a" -lm -pthread -o "$WORK/test-ui"
"$WORK/test-ui" "$OUT"
