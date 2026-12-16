#!/usr/bin/env bash
# Build the "dev" firmware: stock v3.0.7 + telnet/ftp access + `carscreen` helper.
# Only the rootfs partition changes (two scripts + one init service).
#
# Usage: tools/build-devfw.sh [firmware zip]   -> out/dev/GEMINI_PACK.BIN
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
FW="$ROOT/firmware"
OUT="$ROOT/out/dev"
ZIP="${1:-}"

if [ ! -f "$FW/meta.json" ]; then
  [ -n "$ZIP" ] || { echo "usage: $0 <firmware.zip>"; exit 1; }
  python3 -I "$ROOT/tools/fw.py" unpack "$ZIP" "$FW"
fi

# start from a pristine rootfs each time
rm -rf "$FW/parts/rootfs"
unsquashfs -no-xattrs -q -d "$FW/parts/rootfs" "$FW/rootfs.sqfs" >/dev/null

R="$FW/parts/rootfs"
install -m 0755 "$ROOT/overlay/rootfs/sbin/carscreen_dev.sh" "$R/sbin/carscreen_dev.sh"
install -m 0755 "$ROOT/overlay/rootfs/sbin/carscreen"        "$R/sbin/carscreen"
install -m 0755 "$ROOT/overlay/rootfs/sbin/carscreen_boot.sh" "$R/sbin/carscreen_boot.sh"
cat >> "$R/init.rc" <<'EOF'

# carscreen: custom home from NVM (RAM overlay), before the UI starts
on early-boot
    exec /bin/sh /sbin/carscreen_boot.sh

# carscreen: dev access (telnet 23 / ftp 21), see /sbin/carscreen_dev.sh
service carscreen_dev /bin/sh /sbin/carscreen_dev.sh
    class normal_start
    user root
    oneshot
EOF

mkdir -p "$OUT"
python3 -I "$ROOT/tools/fw.py" repack "$FW" "$OUT/GEMINI_PACK.BIN"
echo
echo "Dev firmware: $OUT/GEMINI_PACK.BIN"
echo "Copy it to the root of a FAT32 USB stick (keep the name GEMINI_PACK.BIN)."
