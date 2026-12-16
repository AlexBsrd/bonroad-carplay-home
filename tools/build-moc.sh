#!/usr/bin/env bash
# Build a host moc from Qt 5.3.2 sources with a modern GCC.
# Note: the command-line parser of this old bootstrap misbehaves with recent
# compilers, so the wrapper feeds the header on stdin (moc-5.3.2 <file>).
set -euo pipefail
Q="$1"; OUT="$(mkdir -p "$2" && cd "$2" && pwd)"
WORK="$(mktemp -d)"
mkdir -p "$OUT" "$WORK/cfg/QtCore"
cat > "$WORK/cfg/QtCore/qconfig.h" <<'EOF'
#define QT_ARCH "x86_64"
#define QT_BUILDABI "x86_64-little_endian-lp64"
#define QT_POINTER_SIZE 8
#define QT_NO_ICU
EOF
: > "$WORK/cfg/QtCore/qfeatures.h"

# patch: QStringRef + QLatin1Char needs QStringBuilder in this file
sed -i 's/^\(\s*\)text += description.midRef(lineStart, numChars) + nl;/\1text += description.mid(lineStart, numChars); text += nl;/' \
    "$Q/src/corelib/tools/qcommandlineparser.cpp"

python3 -I - "$Q" > "$WORK/srcs.txt" <<'EOF'
import re, sys
q = sys.argv[1]
t = open(q + '/src/tools/bootstrap/bootstrap.pro').read()
for m in re.findall(r'(\.\./\.\./[\w/]+\.cpp)', t):
    if '_win' in m or '_mac' in m or 'qsystemlibrary' in m:
        continue
    print(q + '/src/tools/bootstrap/' + m)
for f in ['io/qresource.cpp', 'io/qresource_iterator.cpp', 'io/qstandardpaths_unix.cpp']:
    print(q + '/src/corelib/' + f)
for f in ['main', 'moc', 'preprocessor', 'generator', 'parser', 'token']:
    print(q + '/src/tools/moc/' + f + '.cpp')
EOF

INC="-I$WORK/cfg -I$Q/include -I$Q/include/QtCore -I$Q/include/QtCore/5.3.2 -I$Q/include/QtCore/5.3.2/QtCore -I$Q/include/QtXml -I$Q/include/QtXml/5.3.2/QtXml -I$Q/mkspecs/linux-g++ -I$Q/src/tools/moc"
DEF='-DQT_BOOTSTRAPPED -DQT_LITE_UNICODE -DQT_NO_CAST_TO_ASCII -DQT_NO_CODECS -DQT_NO_DATASTREAM -DQT_NO_LIBRARY -DQT_NO_QOBJECT -DQT_NO_SYSTEMLOCALE -DQT_NO_THREAD -DQT_NO_UNICODETABLES -DQT_NO_USING_NAMESPACE -DQT_NO_DEPRECATED -DQT_NO_TRANSLATION -DQT_QMAKE_LOCATION="" -DQT_BUILD_CORE_LIB -DQT_BUILD_XML_LIB -DQT_CRYPTOGRAPHICHASH_ONLY_SHA1'
FL="-std=gnu++11 -fpermissive -w -O0 -fno-delete-null-pointer-checks -fno-lifetime-dse -fno-strict-aliasing"

cat > "$WORK/zshim.c" <<'EOF'
#include <zlib.h>
int z_compress2(Bytef*d,uLongf*dl,const Bytef*s,uLong sl,int lv){return compress2(d,dl,s,sl,lv);}
int z_uncompress(Bytef*d,uLongf*dl,const Bytef*s,uLong sl){return uncompress(d,dl,s,sl);}
EOF
gcc -c "$WORK/zshim.c" -o "$WORK/zshim.o"
xargs -a "$WORK/srcs.txt" -P "$(nproc)" -I{} sh -c 'g++ '"$FL"' -c "{}" '"$INC"' '"$DEF"' -o "'"$WORK"'/$(basename "{}" .cpp).o"'
g++ -o "$OUT/moc-5.3.2.bin" "$WORK"/*.o -lz
cat > "$OUT/moc-5.3.2" <<EOF
#!/bin/sh
# usage: moc-5.3.2 [prelude.h ...] header.h > header.moc
# Preludes (e.g. headers with Q_DECLARE_INTERFACE) are concatenated before the
# header because this moc build cannot follow include paths.
cat "\$@" | "$OUT/moc-5.3.2.bin" 2>/dev/null
st=\$?; [ \$st -eq 0 ] || cat "\$@" | "$OUT/moc-5.3.2.bin" >/dev/null
exit \$st
EOF
chmod +x "$OUT/moc-5.3.2"
rm -rf "$WORK"
echo "moc ready: $OUT/moc-5.3.2"
