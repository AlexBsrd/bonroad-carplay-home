#!/usr/bin/env bash
# Diagnostic update package: writes NOTHING to the screen's flash.
# Same stock GEMINI_PACK.BIN, but the first (init) update script is replaced by one that
# dumps the bootloader's environment (part_sizes, mtdparts, isp_* ...) to the USB stick,
# then aborts like a failed update. Tells exactly why the v3 package is refused.
#
# Usage: tools/build-diagfw.sh  -> out/diag/GEMINI_PACK.BIN
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
mkdir -p "$ROOT/out/diag"
python3 -I - "$ROOT/firmware/GEMINI_PACK.orig.BIN" "$ROOT/out/diag/GEMINI_PACK.BIN" <<'EOF'
import hashlib, struct, sys, zlib
src, dst = sys.argv[1], sys.argv[2]
buf = bytearray(open(src, "rb").read())
O = 0x420                      # uImage "Gemini_ISP_image" (init update script)
MAX = 0xC80 - (O + 64)         # free room before the partition table
script = b"""echo carscreen diagnostic: nothing is written to flash
if test "$isp_if" = usb ; then
    echo isp_if=usb
elif test "$isp_if" = mmc ; then
    echo isp_if=mmc
else
    setenv isp_if usb
    setenv isp_dev 0
    setenv isp_ram_addr 0x1000000
    $isp_if start
fi
fatinfo $isp_if $isp_dev
mw.b $isp_ram_addr 0x0a 0x10
fatwrite $isp_if $isp_dev $isp_ram_addr diag_start.txt 0x10
mw.b $isp_ram_addr 0x00 0x10000
env export -t $isp_ram_addr
fatwrite $isp_if $isp_dev $isp_ram_addr diag_env.txt 0x10000
mtdparts
setenv isp_update_cancel 0x1
exit -1
"""
assert len(script) <= MAX, len(script)
assert buf[O + 32:O + 48] == b"Init update scri"[:16] or buf[0x400:0x410] == b"Gemini_ISP_image"
old = struct.unpack(">I", buf[O + 12:O + 16])[0]
buf[O + 64:O + 64 + max(old, len(script))] = b"\0" * max(old, len(script))
buf[O + 64:O + 64 + len(script)] = script
struct.pack_into(">I", buf, O + 12, len(script))
struct.pack_into(">I", buf, O + 24, zlib.crc32(bytes(buf[O + 64:O + 64 + len(script)])) & 0xFFFFFFFF)
struct.pack_into(">I", buf, O + 4, 0)
struct.pack_into(">I", buf, O + 4, zlib.crc32(bytes(buf[O:O + 64])) & 0xFFFFFFFF)
buf[0xEA:0xEA + 32] = hashlib.md5(bytes(buf[0x400:])).hexdigest().encode()
open(dst, "wb").write(buf)
print("diagnostic package:", dst)
EOF
