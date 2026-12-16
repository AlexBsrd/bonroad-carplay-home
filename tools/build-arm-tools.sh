#!/usr/bin/env bash
# Build the PC-side ARM test tools against the REAL v2 libraries of the head unit
# (extracted from the flash backup), to run under qemu-arm-static on the PC:
#   build/armpreview/preview-arm   home/vehicle/carnet screens rendered with the device Qt 5.3.2
#   build/armpreview/libguard.so   guard-page malloc (LD_PRELOAD) -> faults on heap overflows
#   build/armpreview/libcanspy.so  MCU/CAN tap for the head unit (copied to the key)
#   build/armpreview/metadump      prints signals/slots of any QObject class in a device .so
# Also (re)creates the emulation root build/emu-sysroot (symlinks into the extracted backup).
#
# Needs: ARM GCC 9.2 (arm-linux-gnueabihf-*) in the PATH, qemu-user-static + gdb-multiarch (apt),
#        V2_ROOT = extracted v2 backup (rootfs/ spsdk/ spapp/), default backup/extracted
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
V2="${V2_ROOT:-$ROOT/backup/extracted}"
SDK="$ROOT/sdk"; QT="$SDK/qt/qtbase"; P="$ROOT/plugins/x1home"; T="$ROOT/tools/preview"
B="$ROOT/build/armpreview"; S="$ROOT/build/emu-sysroot"
mkdir -p "$B"

if [ ! -d "$V2/spsdk/qt/lib" ]; then
  echo "extracted v2 backup not found in $V2"
  echo "(unsquashfs mtd8-rootfs..bin -> rootfs, mtd10-spsdk..bin -> spsdk, mtd11-spapp..bin -> spapp)"
  exit 1
fi

# emulation root: same layout as the head unit (/lib, /usr/local = spsdk, /application = spapp)
if [ ! -e "$S/lib" ]; then
  mkdir -p "$S/usr"
  for d in lib bin sbin etc; do ln -sfn "$V2/rootfs/$d" "$S/$d"; done
  ln -sfn "$V2/rootfs/usr/lib" "$S/usr/lib"
  ln -sfn "$V2/spsdk" "$S/usr/local"
  ln -sfn "$V2/spapp" "$S/application"
fi

ARCH="-march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard -mthumb"
INC="-I$SDK/qtcfg-arm -I$QT/include -I$QT/include/QtCore -I$QT/include/QtGui -I$QT/include/QtWidgets -I$SDK/include -I$P -I$B -I$ROOT/build/x1home -I$T"
DEF="-D_GLIBCXX_USE_CXX11_ABI=1 -DQT_NO_DEBUG -DQT_CORE_LIB -DQT_GUI_LIB -DQT_WIDGETS_LIB -DQT_SHARED"
DEF="$DEF -DCARSCREEN_VERSION=\"$(sed -n 's/^VERSION *:= *//p' "$ROOT/plugins/x1home/Makefile")\""   # as on the car
LNK="-L$V2/spsdk/qt/lib -Wl,-rpath-link,$V2/spsdk/qt/lib:$V2/spsdk/lib:$V2/rootfs/lib"

# generated headers (assets, French catalogue, logbook seed) + moc
make -s -C "$P" "$ROOT/build/x1home/assets_data.h" "$ROOT/build/x1home/fr_qm.h" "$ROOT/build/x1home/carnet_seed.h"
for h in canbox homeview vehicle overlays carnet carnetview; do
  "$SDK/bin/moc-5.3.2" "$SDK/include/spappframework/activity.h" "$P/$h.h" > "$B/$h.moc"
done
"$SDK/bin/moc-5.3.2" "$T/stubs.cpp" > "$B/stubs.moc"
cat > "$B/debugstub.cpp" <<'EOF'
#include <cstdio>
#include <QElapsedTimer>
#include "debug.h"
static QElapsedTimer &clk() { static QElapsedTimer c; if (!c.isValid()) c.start(); return c; }
void csTrace(const char *m) { fprintf(stderr, "[trace] %6lld ms %s\n", clk().elapsed(), m); }
void csTracePhase(const char *) {}
// every paint, with its start time (PERF=1 runs of the preview)
ScopedPaint::ScopedPaint(const char *n) : m_name(n), m_startNs(clk().nsecsElapsed()) {}
ScopedPaint::~ScopedPaint() {
    fprintf(stderr, "[paint] %6lld ms %s %.1f ms\n", m_startNs / 1000000, m_name, (clk().nsecsElapsed() - m_startNs) / 1e6);
}
EOF

SRCS="$P/canbox.cpp $P/homeview.cpp $P/theme.cpp $P/vehicle.cpp $P/config.cpp $P/overlays.cpp $P/icons.cpp $P/carnet.cpp $P/carnetview.cpp $P/ui.cpp $T/stubs.cpp $T/main_arm.cpp $B/debugstub.cpp"
arm-linux-gnueabihf-g++ $ARCH -std=gnu++11 -O2 -g -w $DEF $INC $SRCS -o "$B/preview-arm" $LNK -lQt5Widgets -lQt5Gui -lQt5Core -lpthread
arm-linux-gnueabihf-gcc -shared -fPIC -O1 -march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard \
  "$ROOT/tools/guardmalloc/guardmalloc.c" -o "$B/libguard.so"
arm-linux-gnueabihf-gcc -shared -fPIC -O1 -std=gnu99 -march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard \
  "$ROOT/tools/canspy/canspy.c" -o "$B/libcanspy.so" -ldl -lpthread
arm-linux-gnueabihf-gcc -shared -fPIC -O1 -std=gnu99 -march=armv7-a -mfpu=vfpv3 -mfloat-abi=hard \
  "$ROOT/tools/cantap/cantap.c" -o "$B/libcantap.so" -ldl
# self-check of the tap under qemu: open/write/read a stand-in "port" file, expect the [tty] lines
cat > "$B/cantap_test.c" <<'EOT'
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
int main(int c, char **v) { int fd = open(v[1], O_RDWR | O_CREAT | O_TRUNC, 0600); char b[8];
  write(fd, "\x2e\x81\x01", 3); lseek(fd, 0, SEEK_SET); if (read(fd, b, 8) != 3) return 1; close(fd);
  fd = open("/dev/null", O_RDONLY); read(fd, b, 8); close(fd); return 0; }
EOT
arm-linux-gnueabihf-gcc -O1 "$B/cantap_test.c" -o "$B/cantap_test"
arm-linux-gnueabihf-g++ $ARCH -std=gnu++11 -O1 -w -D_GLIBCXX_USE_CXX11_ABI=1 -DQT_CORE_LIB -DQT_SHARED \
  -I"$SDK/qtcfg-arm" -I"$QT/include" -I"$QT/include/QtCore" "$ROOT/tools/metadump/metadump.cpp" -o "$B/metadump" $LNK -lQt5Core -ldl
T=$(mktemp -d); QEMU="$(command -v qemu-arm-static || command -v qemu-arm)"
OUTP=$("$QEMU" -L "$S" -E LD_PRELOAD="$B/libcantap.so" -E CANTAP_DEV="$T/port" "$B/cantap_test" "$T/port" 2>&1 >/dev/null)
rm -rf "$T"
echo "$OUTP" | grep -q "open $T/port" && echo "$OUTP" | grep -q "> 3 2e8101" && echo "$OUTP" | grep -q "< 3 2e8101" \
  && [ "$(echo "$OUTP" | grep -c '\[tty\] t=')" = 3 ] || { echo "cantap self-check FAILED:"; echo "$OUTP"; exit 1; }
echo "cantap self-check OK"
# GOT redirection (plugins/x1home/canbox.cpp) against the real v2 libappmcucommunication:
# the library's own open/read stubs on a stand-in /dev/ttyS1 holding the bytes recorded in the car
arm-linux-gnueabihf-g++ $ARCH -std=gnu++11 -O1 -w $DEF $INC "$ROOT/tools/preview/gottest.cpp" "$P/canbox.cpp" "$B/debugstub.cpp" \
  -o "$B/gottest" $LNK -lQt5Core -ldl
mkdir -p "$S/dev" && cp -f "$ROOT/tools/preview/canbox_sample.bin" "$S/dev/ttyS1"
"$QEMU" -L "$S" -E LD_LIBRARY_PATH=/application/lib:/usr/local/qt/lib:/usr/local/lib:/lib \
  -E LD_PRELOAD='/application/lib/libappframework.so.1.0.0 /application/lib/libsysset.so.1.0.0' "$B/gottest" \
  || { echo "GOT self-check FAILED"; exit 1; }
# info module (restartHome, used to bring the home back after CarPlay): real libappframework + libinfomodule
arm-linux-gnueabihf-g++ $ARCH -std=gnu++11 -O1 -w $DEF $INC "$ROOT/tools/preview/infotest.cpp" -o "$B/infotest" \
  -L$V2/spsdk/qt/lib -L$V2/spapp/lib -Wl,-rpath-link,$V2/spsdk/qt/lib:$V2/spsdk/lib:$V2/rootfs/lib:$V2/spapp/lib \
  -Wl,--unresolved-symbols=ignore-in-shared-libs -lappframework -lQt5Core
"$QEMU" -L "$S" -E LD_LIBRARY_PATH=/application/lib:/usr/local/qt/lib:/usr/local/lib:/lib:/application/lib/module/default \
  -E LD_PRELOAD=/application/lib/libsysset.so.1.0.0 -E QT_QPA_PLATFORM=offscreen "$B/infotest" 2>&1 | grep '^\[infotest\]' \
  | tee /dev/stderr | grep -q "OK$" || { echo "info module self-check FAILED"; exit 1; }
# stock home render for the docs (tools/doc-captures.sh): real libhomelauncher + libappframework, offscreen;
# libscreen1920.so makes the offscreen screen 1920x720 (it is 800x600 and the stock home sizes itself from it)
arm-linux-gnueabihf-g++ $ARCH -std=gnu++11 -O1 -w $DEF $INC "$ROOT/tools/preview/stockhome.cpp" -o "$B/stockhome" \
  -L$V2/spsdk/qt/lib -L$V2/spapp/lib -Wl,-rpath-link,$V2/spsdk/qt/lib:$V2/spsdk/lib:$V2/rootfs/lib:$V2/spapp/lib \
  -Wl,--unresolved-symbols=ignore-in-shared-libs -lappframework -lQt5Widgets -lQt5Gui -lQt5Core
arm-linux-gnueabihf-g++ $ARCH -shared -fPIC -O1 -w $INC "$ROOT/tools/preview/screen1920.cpp" -o "$B/libscreen1920.so"
echo "ARM tools in $B"
echo "  run the preview : tools/run-arm-preview.sh [out_dir]   (GUARD=1 for the guard allocator, GDB=1 for gdb)"
echo "  dump signals    : qemu-arm-static -L $S -E LD_LIBRARY_PATH=/application/lib:/usr/local/qt/lib:/usr/local/lib:/lib \\"
echo "                      -E LD_PRELOAD='/application/lib/libappframework.so.1.0.0 /application/lib/libsysset.so.1.0.0' \\"
echo "                      $B/metadump /application/lib/libappmcucommunication.so.1.0.0 _ZN7Setting16staticMetaObjectE"
