#!/usr/bin/env bash
# Run the ARM preview (device Qt 5.3.2 + glibc 2.30 from your own backup) under qemu-arm.
#   tools/run-arm-preview.sh [out_dir]      GDB=1 to wait for gdb-multiarch on :1234, GUARD=1 for libguard.so
# Settings and logbook live in a temporary folder filled with made-up data (tools/preview/carnet_demo.csv):
#   LIGHTS=1 headlights on (night look), LOGBOOK=file.csv another logbook.
# Build first with tools/build-arm-tools.sh.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
S="$ROOT/build/emu-sysroot"
OUT="${1:-/tmp/carscreen-armprev}"; mkdir -p "$OUT" /tmp/carscreen
DATA="$(mktemp -d)"; trap 'rm -rf "$DATA"' EXIT
cp "${LOGBOOK:-$ROOT/tools/preview/carnet_demo.csv}" "$DATA/carnet.csv"
echo "${LIGHTS:-0}" > "$DATA/lights"
QEMU="$(command -v qemu-arm-static || command -v qemu-arm)"
G=(); [ "${GDB:-0}" = 1 ] && G=(-g 1234)
[ "${GUARD:-0}" = 1 ] && G+=(-E LD_PRELOAD="$ROOT/build/armpreview/libguard.so")
"$QEMU" "${G[@]}" -L "$S" \
  -E LD_LIBRARY_PATH=/usr/local/qt/lib:/usr/local/lib:/lib -E CARSCREEN_DIR="$DATA" \
  -E QT_QPA_PLATFORM=offscreen -E QT_QPA_FONTDIR="$ROOT/assets/fonts" \
  -E QT_PLUGIN_PATH=/usr/local/qt/plugins -E MALLOC_CHECK_="${MALLOC_CHECK_:-0}" \
  "$ROOT/build/armpreview/preview-arm" "$OUT"
