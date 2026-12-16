// cantap: raw tap of the CAN box UART for the head unit's Launcher (LD_PRELOAD).
// Logs every byte the UI reads from / writes to /dev/ttyS1 (the CAN box, see ETAT_DU_PROJET
// "RELEVÉ 1"), before the firmware decodes or drops it. Changes nothing: calls through to libc.
//   [tty] t=<ms> open /dev/ttyS1 fd=N
//   [tty] t=<ms> < 12 2e0301...     bytes read (box -> screen)
//   [tty] t=<ms> > 5 2e8101...      bytes written (screen -> box)
// CANTAP_DEV overrides the device path (tests on the PC). Output capped at 12 MB.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define MAXFD 1024
static unsigned char tapped[MAXFD];
static const char *dev = "/dev/ttyS1";
static long total;
static int (*real_open)(const char *, int, ...);
static int (*real_open64)(const char *, int, ...);
static ssize_t (*real_read)(int, void *, size_t);
static ssize_t (*real_write)(int, const void *, size_t);
static int (*real_close)(int);

static long long nowMs(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

static void dump(char dir, const unsigned char *b, ssize_t n) {
    if (total > 12 * 1024 * 1024) return;
    char line[64 + 2 * 512];
    int k = snprintf(line, 64, "[tty] t=%lld %c %d ", nowMs(), dir, (int)n);
    for (ssize_t i = 0; i < n && i < 512; ++i) k += snprintf(line + k, 3, "%02x", b[i]);
    line[k++] = '\n';
    total += k;
    real_write(2, line, k);   // one write per chunk: lines from different threads do not mix
}

static void resolve(void) {
    if (real_write) return;
    const char *e = getenv("CANTAP_DEV");
    if (e && *e) dev = e;
    real_open = dlsym(RTLD_NEXT, "open");
    real_open64 = dlsym(RTLD_NEXT, "open64");
    real_read = dlsym(RTLD_NEXT, "read");
    real_write = dlsym(RTLD_NEXT, "write");
    real_close = dlsym(RTLD_NEXT, "close");
}

// another library's constructor may call open/read before ours: every hook resolves first
__attribute__((constructor)) static void init(void) {
    resolve();
    char m[160];
    int k = snprintf(m, sizeof m, "[tty] cantap loaded, watching %s\n", dev);
    real_write(2, m, k);
}

static int track(const char *path, int fd) {
    if (fd >= 0 && fd < MAXFD) {
        tapped[fd] = path && strcmp(path, dev) == 0;
        if (tapped[fd]) {
            char m[160];
            int k = snprintf(m, sizeof m, "[tty] t=%lld open %s fd=%d\n", nowMs(), path, fd);
            real_write(2, m, k);
        }
    }
    return fd;
}

int open(const char *path, int flags, ...) {
    resolve();
    mode_t mode = 0;
    if (flags & (O_CREAT | O_TMPFILE)) { va_list ap; va_start(ap, flags); mode = va_arg(ap, mode_t); va_end(ap); }
    return track(path, real_open(path, flags, mode));
}

int open64(const char *path, int flags, ...) {
    resolve();
    mode_t mode = 0;
    if (flags & (O_CREAT | O_TMPFILE)) { va_list ap; va_start(ap, flags); mode = va_arg(ap, mode_t); va_end(ap); }
    return track(path, (real_open64 ? real_open64 : real_open)(path, flags, mode));
}

ssize_t read(int fd, void *buf, size_t n) {
    resolve();
    ssize_t r = real_read(fd, buf, n);
    if (r > 0 && fd >= 0 && fd < MAXFD && tapped[fd]) dump('<', buf, r);
    return r;
}

ssize_t write(int fd, const void *buf, size_t n) {
    resolve();
    ssize_t r = real_write(fd, buf, n);
    if (r > 0 && fd >= 0 && fd < MAXFD && tapped[fd]) dump('>', buf, r);
    return r;
}

int close(int fd) {
    resolve();
    if (fd >= 0 && fd < MAXFD) tapped[fd] = 0;
    return real_close(fd);
}
