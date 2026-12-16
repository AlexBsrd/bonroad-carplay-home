#!/usr/bin/env bash
# Precomputed backgrounds for the head unit (assets/baked), made by the REAL rendering code (compute
# path: gradients, hand-made blur, liquid glass, car + shadow + reflection) under qemu, per ambiance:
#   home_<amb>.jpg      home background + glass (top bar, autonomy panel, buttons) + car
#   veh0_<amb>.jpg      vehicle page, Entretien tab (header, tabs, panels glass)
#   veh1_<amb>.jpg      vehicle page, Carnet tab (header, tabs, cards + timeline glass)
#   pill_<amb>.png, banner_<amb>.png   bottom glass (alpha), car_off_910.png, car_on_910.png
# Backgrounds as JPEG q92 4:4:4 (clean gradients), alpha images as PNG. Rerun after any visual change
# of the backgrounds or glass, then make -C plugins/x1home.  Needs: tools/build-arm-tools.sh, Pillow.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
T=$(mktemp -d)
CARSCREEN_NOBAKED=1 BAKE="$T" "$ROOT/tools/run-arm-preview.sh" "$T/preview" 2>&1 | grep '^bake'
mkdir -p "$ROOT/assets/baked"
python3 -I - "$T" "$ROOT/assets/baked" <<'PY'
import sys, os
from PIL import Image
src, dst = sys.argv[1], sys.argv[2]
total = 0
for f in sorted(os.listdir(src)):
    if not f.endswith('.png'): continue
    name = f[:-4]; im = Image.open(os.path.join(src, f))
    if name.startswith(('home_', 'veh')):
        out = os.path.join(dst, name + '.jpg'); im.convert('RGB').save(out, quality=92, subsampling=0, optimize=True)
    else:
        out = os.path.join(dst, name + '.png'); im.save(out, optimize=True)
    total += os.path.getsize(out); print('%-22s %7d o' % (os.path.basename(out), os.path.getsize(out)))
print('total %d ko' % (total // 1024))
PY
