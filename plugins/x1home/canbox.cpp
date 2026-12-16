#include "canbox.h"
#include "debug.h"

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <sys/mman.h>
#include <unistd.h>

CanBox *CanBox::instance() {
    static CanBox *c = new CanBox();
    return c;
}

void CanBox::feed(const unsigned char *d, int n) {
    for (int i = 0; i < n; ++i) {
        const unsigned char b = d[i];
        if (m_len == 0 && b != 0x2e) continue;          // resync on the start byte
        m_buf[m_len++] = b;
        if (m_len < 3) continue;
        const int need = 4 + m_buf[2];                  // 2e cmd len data.. chk
        if (m_len < need) continue;
        int sum = m_buf[1] + m_buf[2];
        for (int k = 0; k < m_buf[2]; ++k) sum += m_buf[3 + k];
        if (((0xff - sum) & 0xff) == m_buf[need - 1]) {
            ++m_frames;
            emit frame(m_buf[1], QByteArray(reinterpret_cast<const char *>(m_buf + 3), m_buf[2]));
            m_len = 0;
        } else {
            // bad checksum: drop the start byte and rescan what followed it
            const int rest = m_len - 1;
            unsigned char tmp[260];
            memcpy(tmp, m_buf + 1, rest);
            m_len = 0;
            feed(tmp, rest);
        }
    }
}

// ---------------------------------------------------------------- GOT wrappers
static const char kPort[] = "/dev/ttyS1";
static volatile int s_fd = -1;     // the port, as opened by the firmware

static int wrapOpen(const char *path, int flags, ...) {
    mode_t mode = 0;
    if (flags & O_CREAT) { va_list ap; va_start(ap, flags); mode = va_arg(ap, mode_t); va_end(ap); }
    const int fd = ::open(path, flags, mode);
    if (fd >= 0 && path && !strcmp(path, kPort)) {
        s_fd = fd;
        fprintf(stderr, "[canbox] %s opened, fd %d\n", kPort, fd);
    }
    return fd;
}

static ssize_t wrapRead(int fd, void *buf, size_t n) {
    const ssize_t r = ::read(fd, buf, n);
    if (r > 0 && fd == s_fd) CanBox::instance()->feed(static_cast<const unsigned char *>(buf), int(r));
    return r;
}

// screen -> box requests: logged for the protocol analysis (rare: a few per minute)
static ssize_t wrapWrite(int fd, const void *buf, size_t n) {
    const ssize_t r = ::write(fd, buf, n);
    // a lone 0xff is the screen's acknowledgement of each received frame: not logged
    if (r > 0 && fd == s_fd && !(r == 1 && static_cast<const unsigned char *>(buf)[0] == 0xff)) {
        char hex[2 * 64 + 1];
        int k = 0;
        for (ssize_t i = 0; i < r && i < 64; ++i) k += snprintf(hex + k, 3, "%02x", static_cast<const unsigned char *>(buf)[i]);
        hex[k] = 0;
        fprintf(stderr, "[box] > %s\n", hex);
    }
    return r;
}

static int wrapClose(int fd) {
    if (fd == s_fd) s_fd = -1;
    return ::close(fd);
}

struct Target { const char *lib; int patched; };

static int patchObject(struct dl_phdr_info *info, size_t, void *arg) {
    Target *t = static_cast<Target *>(arg);
    if (!info->dlpi_name || !strstr(info->dlpi_name, t->lib)) return 0;
    const ElfW(Addr) base = info->dlpi_addr;
    // glibc relocates d_ptr in place for loaded objects; prelinked/unrelocated values are < base
    auto abs = [base](ElfW(Addr) p) { return p < base ? p + base : p; };
    const ElfW(Dyn) *dyn = nullptr;
    for (int i = 0; i < info->dlpi_phnum; ++i)
        if (info->dlpi_phdr[i].p_type == PT_DYNAMIC) dyn = reinterpret_cast<const ElfW(Dyn) *>(base + info->dlpi_phdr[i].p_vaddr);
    if (!dyn) return 1;
    ElfW(Addr) jmprel = 0, symtab = 0, strtab = 0;
    size_t relsz = 0;
    for (; dyn->d_tag != DT_NULL; ++dyn) {
        switch (dyn->d_tag) {
        case DT_JMPREL: jmprel = abs(dyn->d_un.d_ptr); break;
        case DT_PLTRELSZ: relsz = dyn->d_un.d_val; break;
        case DT_SYMTAB: symtab = abs(dyn->d_un.d_ptr); break;
        case DT_STRTAB: strtab = abs(dyn->d_un.d_ptr); break;
        }
    }
    if (!jmprel || !symtab || !strtab) return 1;
    const ElfW(Rel) *rel = reinterpret_cast<const ElfW(Rel) *>(jmprel);
    const ElfW(Sym) *syms = reinterpret_cast<const ElfW(Sym) *>(symtab);
    const char *strs = reinterpret_cast<const char *>(strtab);
    const long page = sysconf(_SC_PAGESIZE);
    for (size_t i = 0; i < relsz / sizeof(ElfW(Rel)); ++i) {
        const char *name = strs + syms[ELF32_R_SYM(rel[i].r_info)].st_name;
        void *to = nullptr;
        if (!strcmp(name, "open") || !strcmp(name, "open64")) to = reinterpret_cast<void *>(&wrapOpen);
        else if (!strcmp(name, "read")) to = reinterpret_cast<void *>(&wrapRead);
        else if (!strcmp(name, "write")) to = reinterpret_cast<void *>(&wrapWrite);
        else if (!strcmp(name, "close")) to = reinterpret_cast<void *>(&wrapClose);
        if (!to) continue;
        void **slot = reinterpret_cast<void **>(base + rel[i].r_offset);
        void *pageStart = reinterpret_cast<void *>(reinterpret_cast<uintptr_t>(slot) & ~uintptr_t(page - 1));
        if (mprotect(pageStart, page, PROT_READ | PROT_WRITE) != 0) continue;   // GOT is RW here; RELRO would refuse
        *slot = to;
        ++t->patched;
    }
    return 1;
}

int CanBox::install() {
    static int done = -1;
    if (done >= 0) return done;
    Target t{"libappmcucommunication", 0};
    dl_iterate_phdr(patchObject, &t);
    done = t.patched;
    char m[64];
    snprintf(m, sizeof m, "canbox:got %d", done);
    csTrace(m);
    fprintf(stderr, "[canbox] %d GOT entries redirected\n", done);
    return done;
}
#include "canbox.moc"
