#!/usr/bin/env bash
# Prepare the carscreen SDK on Ubuntu / WSL:
#   - ARM hard-float cross compiler
#   - Qt 5.3.2 headers (syncqt) + a host moc 5.3.2
#   - device sysroot: the screen's own libraries, from your flash backup (tools/extract-backup.sh)
#
# Usage: tools/setup-sdk.sh [extracted backup, default backup/extracted]
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SDK="$ROOT/sdk"
V2="$(realpath -m "${1:-${V2_ROOT:-$ROOT/backup/extracted}}")"

need() { command -v "$1" >/dev/null 2>&1; }

echo "== 1/4 packages"
if ! need arm-linux-gnueabihf-g++ || ! need unsquashfs || ! need perl; then
  sudo apt-get update
  sudo apt-get install -y g++ g++-arm-linux-gnueabihf binutils-arm-linux-gnueabihf \
       squashfs-tools perl python3 unzip zlib1g-dev git make
fi

echo "== 2/4 Qt 5.3.2 headers"
if [ ! -d "$SDK/qt/qtbase/include/QtWidgets" ]; then
  mkdir -p "$SDK/qt"
  [ -d "$SDK/qt/qtbase" ] || git clone -q --depth 1 --branch v5.3.2 https://github.com/qt/qtbase.git "$SDK/qt/qtbase"
  (cd "$SDK/qt/qtbase" && perl bin/syncqt.pl -version 5.3.2 -outdir "$PWD" "$PWD" >/dev/null)
fi

# The head unit runs a vendor-modified Qt 5.3.2: QPixmap is 24 bytes there (stock: 16).
# Patch the header so plugins allocate the right size (see docs/pieges.md).
if ! grep -q carscreen_vendor_reserved "$SDK/qt/qtbase/src/gui/image/qpixmap.h"; then
  (cd "$SDK/qt/qtbase" && patch -p1 < "$ROOT/sdk/patches/qtbase-qpixmap-vendor-layout.patch")
fi

echo "== 3/4 host moc 5.3.2"
if [ ! -x "$SDK/bin/moc-5.3.2" ]; then
  "$ROOT/tools/build-moc.sh" "$SDK/qt/qtbase" "$SDK/bin"
fi

echo "== 4/4 sysroot from the backup"
[ -d "$V2/spapp/lib" ] || { echo "extracted backup not found in $V2 (see docs/installation.md)"; exit 1; }
mkdir -p "$SDK/sysroot"
ln -sfn "$V2/rootfs/lib" "$SDK/sysroot/lib"
ln -sfn "$V2/spsdk/qt/lib" "$SDK/sysroot/qtlib"
ln -sfn "$V2/spsdk/lib" "$SDK/sysroot/sdklib"
ln -sfn "$V2/spapp" "$SDK/sysroot/application"

echo "SDK ready. Build with: make -C plugins/x1home"
