// End-to-end check of CanBox::install() against the REAL libappmcucommunication (v2 backup),
// under qemu-arm: patch its GOT, then go through the library's own open/read/close PLT stubs
// on a stand-in /dev/ttyS1 (file under the emulation root holding the bytes recorded in the
// car) and expect every frame at our parser. Run by tools/build-arm-tools.sh.
#include "canbox.h"

#include <QCoreApplication>
#include <cstdio>
#include <dlfcn.h>
#include <link.h>
#include <cstring>

// PLT stubs of libappmcucommunication.so.1.0.0 (v2.0.34, prelinked at 0x42c00000), from objdump
static const unsigned long kOpenPlt = 0x42c10a64, kReadPlt = 0x42c107d0, kClosePlt = 0x42c10764, kWritePlt = 0x42c11030;   // ARM part: write@plt (0x42c1102c) starts with a Thumb "bx pc" prefix

static unsigned long s_bias = ~0ul;
static int findBias(struct dl_phdr_info *i, size_t, void *) {
    if (i->dlpi_name && strstr(i->dlpi_name, "libappmcucommunication")) { s_bias = i->dlpi_addr; return 1; }
    return 0;
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (!dlopen("libappmcucommunication.so.1", RTLD_LAZY | RTLD_GLOBAL)) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 2; }
    dl_iterate_phdr(findBias, nullptr);
    int frames = 0;
    QByteArray info;
    QObject::connect(CanBox::instance(), &CanBox::frame, [&](int cmd, const QByteArray &d) {
        ++frames;
        if (cmd == 0x35 && info.isEmpty()) info = d;
    });
    const int patched = CanBox::install();
    typedef int (*OpenFn)(const char *, int, ...);
    typedef long (*ReadFn)(int, void *, unsigned long);
    typedef int (*CloseFn)(int);
    OpenFn op = reinterpret_cast<OpenFn>(s_bias + kOpenPlt);
    ReadFn rd = reinterpret_cast<ReadFn>(s_bias + kReadPlt);
    CloseFn cl = reinterpret_cast<CloseFn>(s_bias + kClosePlt);
    const int fd = op("/dev/ttyS1", 2);
    unsigned char b;
    long total = 0;
    while (fd >= 0 && rd(fd, &b, 1) == 1) ++total;   // 1 byte per read, like rzc_can_serial_read
    typedef long (*WriteFn)(int, const void *, unsigned long);
    WriteFn wr = reinterpret_cast<WriteFn>(s_bias + kWritePlt);
    const int wfd = op("/tmp/gottest_write", 0101 | 01000, 0600);   // O_WRONLY|O_CREAT|O_TRUNC: not the port
    const long written = wr(wfd, "\x2e\x81\x01\x01\x7c", 5)          // other fd: passes through, not logged
                       + wr(fd, "\x2e\x81\x01\x01\x7c", 5);          // the port (stand-in file): logged "[box] >"
    cl(wfd);
    cl(fd);
    app.processEvents();
    const bool ok = patched == 5 && fd >= 0 && total == 3342 && frames == 216 && written == 10
                 && info == QByteArray::fromHex("0400030e039558015194003300");
    fprintf(stderr, "[gottest] bias %#lx, %d GOT entries, fd %d, %ld bytes, %d frames, 0x35 %s -> %s\n",
            s_bias, patched, fd, total, frames, info.toHex().constData(), ok ? "OK" : "FAILED");
    return ok ? 0 : 1;
}
