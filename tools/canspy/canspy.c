// canspy: LD_PRELOAD tap for the head unit's MCU/CAN message path (diagnostic only).
// Loaded into the relaunched Launcher by gemn_auto.sh, RAM only. Interposes:
//  - HcProtocolWrapper::HcProtocolWrapper(HcProtocol const&)  (every MCU protocol message)
//  - rzc_*_can_data_handler(frame)                           (raw CAN-box frames)
// Each distinct message content is printed once to stderr (the launcher log on the key),
// with a summary of counts every 10 s. The original functions are always called.
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdint.h>

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;

#define SLOTS 512
struct seen { uint32_t key; uint32_t count; uint32_t hash; };
static struct seen table[SLOTS];
static long long lastSummary;

static long long nowMs(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}

static uint32_t fnv(const unsigned char *p, int n) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; ++i) { h ^= p[i]; h *= 16777619u; }
    return h;
}

// returns 1 if (key, content) is new
static int note(uint32_t key, uint32_t h) {
    for (int i = 0; i < SLOTS; ++i) {
        struct seen *s = &table[(key + i) % SLOTS];
        if (s->count == 0) { s->key = key; s->count = 1; s->hash = h; return 1; }
        if (s->key == key) { s->count++; if (s->hash != h) { s->hash = h; return 1; } return 0; }
    }
    return 1;
}

static void summary(long long t) {
    if (t - lastSummary < 10000) return;
    lastSummary = t;
    fprintf(stderr, "[spy-summary] t=%lld", t);
    for (int i = 0; i < SLOTS; ++i)
        if (table[i].count) fprintf(stderr, " %08x=%u", table[i].key, table[i].count);
    fprintf(stderr, "\n");
}

static void hexdump(const char *tag, uint32_t key, const unsigned char *p, int n, long long t) {
    char buf[3 * 160 + 1];
    if (n > 160) n = 160;
    int k = 0;
    for (int i = 0; i < n; ++i) k += sprintf(buf + k, "%02x", p[i]);
    buf[k] = 0;
    fprintf(stderr, "[spy] t=%lld %s key=%08x len=%d %s\n", t, tag, key, n, buf);
}

// ---------------------------------------------------------------- HcProtocolWrapper ctor
// HcProtocol: +0 int type, +4 int sub, +12 payload*. For type 3 (car) payload is HcCar:
// +0 int cmd, +4 int sub, +8 ushort len, +12 uchar *data.
typedef void *(*ctor_t)(void *self, const void *proto);
void *_ZN17HcProtocolWrapperC1ERK10HcProtocol(void *self, const void *proto) {
    static ctor_t orig;
    if (!orig) orig = (ctor_t)dlsym(RTLD_NEXT, "_ZN17HcProtocolWrapperC1ERK10HcProtocol");
    if (proto) {
        const int *pr = (const int *)proto;
        int type = pr[0], sub = pr[1];
        const unsigned char *payload = *(const unsigned char *const *)((const char *)proto + 12);
        long long t = nowMs();
        pthread_mutex_lock(&mu);
        if (type == 3 && payload) {
            const int *car = (const int *)payload;
            int cmd = car[0], csub = car[1];
            unsigned short len = *(const unsigned short *)(payload + 8);
            const unsigned char *data = *(const unsigned char *const *)(payload + 12);
            uint32_t key = 0x03000000u | ((cmd & 0xfff) << 12) | (csub & 0xfff);
            if (data && len) {
                if (note(key, fnv(data, len))) hexdump("car", key, data, len, t);
            } else if (note(key, 0)) {
                fprintf(stderr, "[spy] t=%lld car key=%08x cmd=%d sub=%d (no data)\n", t, key, cmd, csub);
            }
        } else {
            uint32_t key = ((type & 0xff) << 24) | (sub & 0xffffff);
            if (note(key, payload ? fnv(payload, 16) : 0)) {
                if (payload) hexdump("msg", key, payload, 16, t);
                else fprintf(stderr, "[spy] t=%lld msg key=%08x type=%d sub=%d\n", t, key, type, sub);
            }
        }
        summary(t);
        pthread_mutex_unlock(&mu);
    }
    return orig ? orig(self, proto) : self;
}

// ---------------------------------------------------------------- rzc CAN-box frames
// frame: +0 head, +1 cmd, +2 len, +3.. data (RZC protocol)
typedef long (*fn4_t)(long, long, long, long);
static void spyFrame(const char *name, const unsigned char *f) {
    if (!f) return;
    int n = 3 + f[2] + 1;
    if (n > 64) n = 64;
    uint32_t key = 0x52000000u | (fnv((const unsigned char *)name, (int)strlen(name)) & 0xff00) | f[1];
    long long t = nowMs();
    pthread_mutex_lock(&mu);
    if (note(key, fnv(f, n))) {
        char tag[64];
        snprintf(tag, sizeof tag, "rzc:%s", name);
        hexdump(tag, key, f, n, t);
    }
    summary(t);
    pthread_mutex_unlock(&mu);
}

#define HOOK(fname)                                                        \
    long fname(long a, long b, long c, long d) {                           \
        static fn4_t orig;                                                 \
        if (!orig) orig = (fn4_t)dlsym(RTLD_NEXT, #fname);                 \
        spyFrame(#fname, (const unsigned char *)a);                        \
        return orig ? orig(a, b, c, d) : 0;                                \
    }

HOOK(rzc_bmw_can_data_handler)
HOOK(rzc_baojun_can_data_handler)
HOOK(rzc_beijing_can_data_handler)
HOOK(rzc_benteng_can_data_handler)
HOOK(rzc_fiat_can_data_handler)
HOOK(rzc_ford_can_data_handler)
HOOK(rzc_gm_can_data_handler)
HOOK(rzc_guangqi_can_data_handler)
HOOK(rzc_honda_can_data_handler)
HOOK(rzc_hyundai_can_data_handler)
HOOK(rzc_jeep_can_data_handler)
HOOK(rzc_mitsubishi_can_data_handler)
HOOK(rzc_nissan_can_data_handler)
HOOK(rzc_old_mazda_can_data_handler)
HOOK(rzc_peugeot_can_data_handler)
HOOK(rzc_toyota_can_data_handler)
HOOK(rzc_vmpq_can_data_handler)
HOOK(rzc_vwmqb_can_data_handler)

// ---------------------------------------------------------------- C entry points of the MCU channel
// notify_*_event(cmd, sub, data*, len) build an HcProtocol on the stack and call callback_notify();
// hc_protocol_initialize() starts the channel. Log every call (deduplicated by content).
static void spyCall(const char *name, long a, long b, long c, long d, int dumpData) {
    long long t = nowMs();
    pthread_mutex_lock(&mu);
    uint32_t key = 0x4e000000u | (fnv((const unsigned char *)name, (int)strlen(name)) & 0xfff000) | ((uint32_t)a & 0xfff);
    uint32_t h = fnv((const unsigned char *)&b, sizeof b);
    int n = (int)(d & 0xffff);
    if (dumpData && c && n > 0 && n < 4096) h ^= fnv((const unsigned char *)c, n > 160 ? 160 : n);
    if (note(key, h)) {
        if (dumpData && c && n > 0 && n < 4096) {
            char tag[96];
            snprintf(tag, sizeof tag, "%s(a=%ld,b=%ld)", name, a, b);
            hexdump(tag, key, (const unsigned char *)c, n, t);
        } else {
            fprintf(stderr, "[spy] t=%lld %s(%#lx, %#lx, %#lx, %#lx)\n", t, name, a, b, c, d);
        }
    }
    summary(t);
    pthread_mutex_unlock(&mu);
}

#define HOOKC(fname, dump)                                                 \
    long fname(long a, long b, long c, long d) {                           \
        static fn4_t orig;                                                 \
        if (!orig) orig = (fn4_t)dlsym(RTLD_NEXT, #fname);                 \
        spyCall(#fname, a, b, c, d, dump);                                 \
        return orig ? orig(a, b, c, d) : 0;                                \
    }

HOOKC(notify_car_event, 1)
HOOKC(notify_key_event, 0)
HOOKC(notify_control_event, 0)
HOOKC(notify_radio_event, 0)
HOOKC(notify_bt_event, 0)
HOOKC(report_key_event, 0)
HOOKC(hc_protocol_initialize, 0)

// notify_canbox_event has a 5th (stack) argument: forward it too.
typedef long (*fn5_t)(long, long, long, long, long);
long notify_canbox_event(long a, long b, long c, long d, long e) {
    static fn5_t orig;
    if (!orig) orig = (fn5_t)dlsym(RTLD_NEXT, "notify_canbox_event");
    spyCall("notify_canbox_event", a, b, c, d, 1);
    return orig ? orig(a, b, c, d, e) : 0;
}

// callback_notify(HcProtocol *): +0 type, +4 sub, +12 payload*
typedef long (*fn1_t)(long);
long callback_notify(long a) {
    static fn1_t orig;
    if (!orig) orig = (fn1_t)dlsym(RTLD_NEXT, "callback_notify");
    if (a) {
        const int *pr = (const int *)a;
        const unsigned char *payload = *(const unsigned char *const *)((const char *)a + 12);
        spyCall("callback_notify", pr[0], pr[1], (long)payload, payload ? 16 : 0, 1);
    }
    return orig ? orig(a) : 0;
}

__attribute__((constructor)) static void init(void) {
    setvbuf(stdout, NULL, _IOLBF, 0);   // flush the firmware's own printf lines (e.g. "Unimplemented CAN CMD")
    fprintf(stderr, "[spy] canspy loaded\n");
}
