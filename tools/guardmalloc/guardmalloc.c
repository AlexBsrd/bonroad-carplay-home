// Debug allocator for the ARM preview under qemu (PC only, never on the head unit).
// Every block ends right before a PROT_NONE page, so a write past the end faults
// on the offending instruction. The SIGSEGV handler prints pc/lr, the fault
// address, /proc/self/maps and a raw stack dump to stderr.
#define _GNU_SOURCE
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <stdio.h>

#define PAGE 4096u
#define MAGIC 0x6775617du

struct hdr { uint32_t magic; uint32_t size; void *base; uint32_t maplen; };

static void *alloc_aligned(size_t n, size_t align) {
    if (align < 8) align = 8;
    size_t need = n + sizeof(struct hdr) + align;
    size_t data_pages = (need + PAGE - 1) / PAGE;
    size_t maplen = (data_pages + 1) * PAGE;
    uint8_t *base = mmap(0, maplen, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (base == MAP_FAILED) return 0;
    uint8_t *guard = base + data_pages * PAGE;
    mprotect(guard, PAGE, PROT_NONE);
    uintptr_t p = (uintptr_t)guard - n;
    p &= ~(uintptr_t)(align - 1);                 // end lands at most align-1 bytes before the guard
    if (p < (uintptr_t)base + sizeof(struct hdr)) p = ((uintptr_t)base + sizeof(struct hdr) + align - 1) & ~(uintptr_t)(align - 1);
    struct hdr *h = (struct hdr *)(p - sizeof(struct hdr));
    h->magic = MAGIC; h->size = (uint32_t)n; h->base = base; h->maplen = (uint32_t)maplen;
    return (void *)p;
}

static struct hdr *hdr_of(void *p) {
    struct hdr *h = (struct hdr *)((uint8_t *)p - sizeof(struct hdr));
    return h->magic == MAGIC ? h : 0;
}

void *malloc(size_t n) { return alloc_aligned(n ? n : 1, 8); }
void free(void *p) {
    if (!p) return;
    struct hdr *h = hdr_of(p);
    if (!h) return;                               // not ours (early ld.so memory): leak it
    h->magic = 0;
    munmap(h->base, h->maplen);
}
void *calloc(size_t a, size_t b) { return malloc(a * b); }   // fresh mmap pages are zeroed
void *realloc(void *p, size_t n) {
    if (!p) return malloc(n);
    struct hdr *h = hdr_of(p);
    void *q = malloc(n);
    if (q && h) memcpy(q, p, h->size < n ? h->size : n);
    free(p);
    return q;
}
void *memalign(size_t al, size_t n) { return alloc_aligned(n ? n : 1, al); }
int posix_memalign(void **out, size_t al, size_t n) { *out = alloc_aligned(n ? n : 1, al); return *out ? 0 : 12; }
void *aligned_alloc(size_t al, size_t n) { return alloc_aligned(n ? n : 1, al); }
void *valloc(size_t n) { return alloc_aligned(n ? n : 1, PAGE); }
size_t malloc_usable_size(void *p) { struct hdr *h = p ? hdr_of(p) : 0; return h ? h->size : 0; }

static void wr(const char *s) { write(2, s, strlen(s)); }

static void on_segv(int sig, siginfo_t *si, void *ucv) {
    char b[256];
    ucontext_t *uc = (ucontext_t *)ucv;
    unsigned long sp = uc->uc_mcontext.arm_sp;
    int n = snprintf(b, sizeof b, "\nGUARD FAULT sig=%d addr=%p pc=%lx lr=%lx sp=%lx r0=%lx r1=%lx r2=%lx r3=%lx\n",
                     sig, si->si_addr, uc->uc_mcontext.arm_pc, uc->uc_mcontext.arm_lr, sp,
                     uc->uc_mcontext.arm_r0, uc->uc_mcontext.arm_r1, uc->uc_mcontext.arm_r2, uc->uc_mcontext.arm_r3);
    write(2, b, n);
    wr("---maps---\n");
    int mf = open("/proc/self/maps", O_RDONLY);
    if (mf >= 0) { int r; while ((r = read(mf, b, sizeof b)) > 0) write(2, b, r); close(mf); }
    wr("---stack---\n");
    unsigned long *s = (unsigned long *)sp;
    for (int i = 0; i < 1024; i += 4) {
        n = snprintf(b, sizeof b, "%08lx %08lx %08lx %08lx\n", s[i], s[i + 1], s[i + 2], s[i + 3]);
        write(2, b, n);
    }
    wr("---end---\n");
    signal(sig, SIG_DFL);
    raise(sig);
}

__attribute__((constructor)) static void init(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_segv;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    static char altstack[65536];
    stack_t st = { .ss_sp = altstack, .ss_size = sizeof altstack, .ss_flags = 0 };
    sigaltstack(&st, 0);
    sigaction(SIGSEGV, &sa, 0);
    sigaction(SIGBUS, &sa, 0);
}
