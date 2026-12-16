#!/usr/bin/env bash
# Build the host preview of the x1home UI against a desktop Qt 5 (aqtinstall) and render PNGs.
#   tools/preview/build.sh [out_dir]       (ambiance: headlights only)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
QT="${QT_HOST:-$HOME/Qt/5.15.2/gcc_64}"
B="$ROOT/build/preview"; P="$ROOT/plugins/x1home"; T="$ROOT/tools/preview"
mkdir -p "$B"
make -s -C "$P" "$ROOT/build/x1home/assets_data.h" "$ROOT/build/x1home/fr_qm.h" "$ROOT/build/x1home/carnet_seed.h" >/dev/null
for h in homeview vehicle overlays carnet carnetview; do "$QT/bin/moc" -I"$ROOT/sdk/include" "$P/$h.h" -o "$B/$h.moc"; done
"$QT/bin/moc" -I"$ROOT/sdk/include" "$T/stubs.cpp" -o "$B/stubs.moc"
INC="-I$QT/include -I$QT/include/QtCore -I$QT/include/QtGui -I$QT/include/QtWidgets -I$ROOT/sdk/include -I$P -I$B -I$ROOT/build/x1home"
SRCS="$P/homeview.cpp $P/theme.cpp $P/vehicle.cpp $P/config.cpp $P/overlays.cpp $P/icons.cpp $P/carnet.cpp $P/carnetview.cpp $P/ui.cpp $T/stubs.cpp $T/main.cpp"
g++ -std=gnu++11 -O1 -fPIC -w $INC $SRCS -o "$B/preview" -L"$QT/lib" -Wl,-rpath,"$QT/lib" -lQt5Widgets -lQt5Gui -lQt5Core
OUT="${1:-$B/out}"
QT_QPA_PLATFORM=offscreen QT_QPA_FONTDIR="$ROOT/assets/fonts" "$B/preview" "$OUT"
echo "previews in $OUT"
