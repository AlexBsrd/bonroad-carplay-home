#!/usr/bin/env bash
# Pictures of the README, made on the PC with the real code (nothing on the car):
#   - ours: ARM preview (tools/run-arm-preview.sh) by day and by night, and the CAN replay (radars,
#     notifications, goodbye);
#   - stock: the real libhomelauncher.so of your backup with the real libappframework (stockhome).
# Build first: make -C plugins/x1home && tools/build-arm-tools.sh.   Needs Pillow (JPEG output).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
S="$ROOT/build/emu-sysroot"; V2="${V2_ROOT:-$ROOT/backup/extracted}"; B="$ROOT/build/armpreview"
OUT="$ROOT/docs/captures"; TMP="$(mktemp -d)"
QEMU="$(command -v qemu-arm-static || command -v qemu-arm)"
mkdir -p "$OUT"
for amb in jour nuit; do       # ambiance = headlights
  LIGHTS=$([ $amb = nuit ] && echo 1 || echo 0) PREVIEW_DATA=1 "$ROOT/tools/run-arm-preview.sh" "$TMP/$amb" > "$TMP/$amb.log" 2>&1
done
REPLAY="$ROOT/tools/preview/canbox_sample.bin" "$ROOT/tools/run-arm-preview.sh" "$TMP/replay" > "$TMP/replay.log" 2>&1 \
  || { grep FAIL "$TMP/replay.log"; exit 1; }
( "$QEMU" -L "$S" -E LD_LIBRARY_PATH=/application/lib:/usr/local/qt/lib:/usr/local/lib:/lib:/application/lib/module/default:/application/lib/module \
  -E LD_PRELOAD="/application/lib/libsysset.so.1.0.0 $B/libscreen1920.so" -E QT_QPA_PLATFORM=offscreen \
  -E QT_QPA_FONTDIR=/application/fonts -E QT_PLUGIN_PATH=/usr/local/qt/plugins \
  "$B/stockhome" "$V2/spapp/lib/activity/default/libhomelauncher.so" "$TMP/origine_accueil.png" 4000 > "$TMP/stock.log" 2>&1; true ) 2>/dev/null || true   # segfault at exit (framework teardown), after the save
python3 - "$TMP" "$OUT" <<'PY'
import sys, pathlib
from PIL import Image
tmp, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
pics = {
    "origine_accueil": "origine_accueil.png",
    "x1_accueil_jour": "jour/home_8200ms.png", "x1_accueil_nuit": "nuit/home_8200ms.png",
    "x1_vehicule": "jour/vehicle.png", "x1_carnet": "jour/carnet.png", "x1_carnet_ajout": "jour/carnet_ajout.png",
    "x1_rappel": "jour/rappel_vidange.png", "x1_radars": "replay/replay_radar.png",
    "x1_notification": "replay/replay_toast.png", "x1_verglas": "replay/replay_verglas.png",
    "x1_au_revoir": "replay/replay_goodbye.png",
}
for name, src in pics.items():
    p = tmp / src
    if not p.exists():
        print("MANQUANT", src); continue
    Image.open(p).convert("RGB").save(out / f"{name}.jpg", quality=86, optimize=True)
    print(out / f"{name}.jpg")
PY
rm -rf "$TMP"
