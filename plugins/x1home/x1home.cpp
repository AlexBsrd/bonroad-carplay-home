// carscreen home for the BMW X1 E84 (BONROAD QD505-QD517, firmware v2.0.34).
#include "x1home.h"
#include "carnet.h"
#include "config.h"
#include "homeview.h"
#include "overlays.h"
#include "theme.h"
#include "vehicle.h"

#include <QDebug>
#include <QFile>
#include <QTimer>

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <signal.h>
#include <execinfo.h>
#include <ucontext.h>

using namespace spappframework;

#include "debug.h"

static const char *kTracePath = "/media/flash/nvm/carscreen/trace.log";
static const char *kPhasePath = "/media/flash/nvm/carscreen/phase.log";

// Crash-proof trace: append one line to NVM (persistent) and fsync, so the last
// step before a crash survives the watchdog reboot. Debug aid for bring-up.
void csTrace(const char *msg) {
    int fd = ::open(kTracePath, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd < 0) return;
    ::write(fd, msg, strlen(msg));
    ::write(fd, "\n", 1);
    ::fsync(fd);
    ::close(fd);
}

#include <QElapsedTimer>
#include <QHash>

namespace {
struct PerfStat { long long sum = 0, max = 0; int n = 0; long long since = 0; };
QElapsedTimer &perfClock() { static QElapsedTimer c; if (!c.isValid()) c.start(); return c; }
}

ScopedPaint::ScopedPaint(const char *name) : m_name(name), m_startNs(perfClock().nsecsElapsed()) {}

ScopedPaint::~ScopedPaint() {
    static QHash<const char *, PerfStat> stats;
    const long long now = perfClock().nsecsElapsed();
    PerfStat &s = stats[m_name];
    const long long d = now - m_startNs;
    if (!s.since) s.since = now;
    s.sum += d; s.n++; if (d > s.max) s.max = d;
    if (now - s.since >= 2000000000LL) {
        fprintf(stderr, "[perf] %s: %d frames/%.1fs, avg %.1f ms, max %.1f ms\n", m_name, s.n,
                (now - s.since) / 1e9, s.sum / 1e6 / s.n, s.max / 1e6);
        s = PerfStat();
        s.since = now;
    }
}

// High-frequency phase marker: overwrite a 1-line file so only the latest survives.
void csTracePhase(const char *msg) {
    int fd = ::open(kPhasePath, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    if (fd < 0) return;
    ::write(fd, msg, strlen(msg));
    ::write(fd, "\n", 1);
    ::fsync(fd);
    ::close(fd);
}

// Our own SIGSEGV/SIGABRT handler: record the faulting PC/LR/addr and a backtrace
// to NVM, then chain to the default action. Installed after DirectFB's own handler
// (in the activity ctor) so ours runs first. Bring-up aid only.
extern "C" void csCrashHandler(int sig, siginfo_t *si, void *ucv) {
    // the trace (rotated at each boot by boot.sh) and crash.log (never rotated: a crash on one trip is
    // still there after the next boots; boot.sh starts a new file past 256 kB)
    const char *paths[2] = {kTracePath, "/media/flash/nvm/carscreen/crash.log"};
    for (int f = 0; f < 2; ++f) {
    int fd = ::open(paths[f], O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd >= 0) {
        char b[256];
        unsigned long sp = 0;
#if defined(__arm__)
        ucontext_t *uc = (ucontext_t *)ucv;
        unsigned long *R = &uc->uc_mcontext.arm_r0;
        sp = uc->uc_mcontext.arm_sp;
        int n = snprintf(b, sizeof b,
            "CRASH sig=%d addr=%p\npc=%lx lr=%lx sp=%lx\n"
            "r0=%lx r1=%lx r2=%lx r3=%lx r4=%lx r5=%lx r6=%lx r7=%lx\n",
            sig, si ? si->si_addr : 0,
            uc->uc_mcontext.arm_pc, uc->uc_mcontext.arm_lr, sp,
            R[0], R[1], R[2], R[3], R[4], R[5], R[6], R[7]);
        ::write(fd, b, n);
#else
        (void)ucv;
#endif
        // process memory map (exact load addresses for this run)
        int mf = ::open("/proc/self/maps", O_RDONLY);
        if (mf >= 0) {
            ::write(fd, "---maps---\n", 11);
            char buf[1024]; int r;
            while ((r = ::read(mf, buf, sizeof buf)) > 0) ::write(fd, buf, r);
            ::close(mf);
        }
        // raw stack dump (reconstruct the call chain offline)
        if (sp) {
            ::write(fd, "---stack---\n", 12);
            unsigned long *s = (unsigned long *)sp;
            for (int i = 0; i < 512; i += 4) {
                int n2 = snprintf(b, sizeof b, "%08lx %08lx %08lx %08lx\n",
                                  s[i], s[i + 1], s[i + 2], s[i + 3]);
                ::write(fd, b, n2);
            }
        }
        ::write(fd, "---end---\n", 10);
        ::fsync(fd);
        ::close(fd);
    }
    }
    ::signal(sig, SIG_DFL);
    ::raise(sig);
}

static void csInstallCrashHandler() {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = csCrashHandler;
    sa.sa_flags = SA_SIGINFO;
    sigemptyset(&sa.sa_mask);
    ::sigaction(SIGSEGV, &sa, 0);
    ::sigaction(SIGABRT, &sa, 0);
    ::sigaction(SIGBUS, &sa, 0);
    ::sigaction(SIGILL, &sa, 0);
    ::sigaction(SIGFPE, &sa, 0);
}

// Same activity name as the stock home (HomeLauncher::HomeLauncher passes "home" to ActivityProperty).
// The framework starts "home" when CarPlay / Android Auto / HiCar stop (ActivityManagerImpl::stopActivity),
// and MediaView::returnToHome does too. v1-v20 used "carhome": "Activity: home is not exit!", black screen.
static const char *kName = "home";

X1HomeProperty::X1HomeProperty(QStringList &icons)
    // type DEFAULT (1) => the framework registers us as the default (home) activity and
    // starts us via runDefaultActivty. resume 0, like the stock HomeLauncher.
    : ActivityProperty(QString::fromLatin1(kName), ACTIVITY_TYPE_DEFAULT,
                       QSharedPointer<ActivityEventCbk>(), icons,
                       TRIGGER_PRIORITY_DEFAULT, ANM_NONE, RESUME_NONE) {}

QString X1HomeProperty::getDispString() const { return QStringLiteral("Accueil"); }
QSharedPointer<QStringList> X1HomeProperty::getDependModules() const {
    // Must be a valid QSharedPointer<QStringList> (see activity.h). The home depends
    // on no extra modules, so an empty but valid list.
    return QSharedPointer<QStringList>(new QStringList());
}

X1HomeActivity::X1HomeActivity() : QObject(nullptr) {
    csTrace("ctor:enter");
    csInstallCrashHandler();
    qDebug() << "[carscreen] x1home loaded";
    // Keep the constructor lightweight: Launcher may instantiate the plugin while
    // scanning activities from a non-GUI thread, so no QObject/QWidget children,
    // signal connections or translators here. All of that happens in onCreat(),
    // which the framework calls on the GUI thread. Only build the tile metadata.
    QStringList icons;
    m_property = QSharedPointer<ActivityProperty>(new X1HomeProperty(icons));
    csTrace("ctor:return");
}

X1HomeActivity::~X1HomeActivity() {}

// Started at boot (permanent install, init service): stdout/stderr are the serial console. Keep the UI's
// log (CAN box frames, [perf]...) in RAM instead, for a USB key to collect; capped at 8 MB.
// Started by the key script, they already are a file in /tmp: left alone.
static bool logToRam() {
    struct stat st;
    if (fstat(2, &st) == 0 && S_ISREG(st.st_mode)) return false;
    ::mkdir("/tmp/carscreen", 0755);
    const int fd = ::open("/tmp/carscreen/launcher.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) return false;
    ::dup2(fd, 1);
    ::dup2(fd, 2);
    ::close(fd);
    csTrace("log:ram");
    return true;
}

// Permanent install: the log collector (NVM collect.sh) is started from here, as a child of the UI, so
// it lives as long as the UI (started by the boot hook it died with the TouchCali service). Double fork,
// own session, no inherited descriptors (only async-signal-safe calls between fork and exec).
static void startCollector() {
    static const char kCollect[] = "/media/flash/nvm/carscreen/collect.sh";
    if (::access(kCollect, R_OK) != 0) return;
    const pid_t p = ::fork();
    if (p == 0) {
        ::setsid();
        if (::fork() == 0) {
            const int nul = ::open("/dev/null", O_RDWR);
            ::dup2(nul, 0); ::dup2(nul, 1); ::dup2(nul, 2);
            for (int fd = 3; fd < 1024; ++fd) ::close(fd);
            ::execl("/bin/sh", "sh", kCollect, (char *)nullptr);
            ::_exit(127);
        }
        ::_exit(0);
    }
    if (p > 0) ::waitpid(p, nullptr, 0);
    csTrace(p > 0 ? "collect:started" : "collect:fork failed");
}

static void capLog() {
    struct stat st;
    if (fstat(2, &st) == 0 && S_ISREG(st.st_mode) && st.st_size > 8 * 1024 * 1024) ::ftruncate(2, 0);
}

void X1HomeActivity::initServices() {
    if (m_servicesReady) return;
    m_servicesReady = true;
    if (logToRam()) {   // started at boot by the permanent install
        startCollector();
        Vehicle::carChannelDelayMs = 1000;
    }
    connectInfoModule();
    QTimer *cap = new QTimer(this);
    connect(cap, &QTimer::timeout, []() { capLog(); });
    cap->start(60000);

    // services that live as long as the UI process (GUI thread)
    csTrace("svc:config");   Config::ensureDefaults();
    csTrace("svc:theme");    Theme::init();
    csTrace("svc:vehicle");  Vehicle::instance();
    csTrace("svc:carnet");   Carnet::instance();
    csTrace("svc:volume");   VolumeHook::install();
    csTrace("svc:goodbye");  Goodbye::install();
    csTrace("svc:frenchfix"); FrenchFix::install();
    csTrace("svc:done");

    // boot safety (see /sbin/carscreen_boot.sh): the home ran fine, reset the failure counter
    QTimer *ok = new QTimer(this);
    ok->setSingleShot(true);
    connect(ok, &QTimer::timeout, []() {
        QFile f(Config::dir() + QStringLiteral("/bootfail"));
        if (f.open(QIODevice::WriteOnly)) f.write("0\n");
    });
    ok->start(20000);
}

// Same life cycle as the stock HomeLauncher (disassembled): onCreat builds the view only the first time
// (the framework calls it again, e.g. when the system services are up and when coming back from CarPlay),
// then shows it and gives it the keyboard focus (car keys); onDestory only HIDES it. Deleting it there
// (v1-v18) left the framework with a dangling pointer: black screen when coming back from CarPlay (11/12).
int X1HomeActivity::onCreat() {
    csTrace("onCreat:enter");
    initServices();
    if (!m_view) {
        csTrace("onCreat:newview");
        QWidget *parent = UIManager::getUIHerarchy(UI_HERARCHY_APP);
        m_view = new HomeView(parent);
        m_view->setGeometry(parent ? parent->rect() : QRect(0, 0, 1920, 720));
        m_property->setUiObj(m_view);
    } else {
        csTrace("onCreat:reuse");
    }
    m_view->show();
    m_view->setFocusPolicy(Qt::StrongFocus);
    m_view->setFocus(Qt::OtherFocusReason);
    m_view->restartIntro();
    csTrace("onCreat:done");
    return 0;
}

// The stock home listens to the system module "info": restartHome() / refreshHomeSig() are emitted from
// InfoModule::customEvent when the system wants the home back (e.g. leaving CarPlay). Without this, nothing
// brought our home back: black screen when returning from CarPlay (11/12, v1-v19).
// Same calls as HomeLauncher::connectCbkToModule: ModuleManager::self()->getModule("info")->getModuleObj().
void X1HomeActivity::connectInfoModule() {
    QSharedPointer<ModuleManager> mm = ModuleManager::self();
    if (!mm) { csTrace("info:no module manager"); return; }
    struct SharedRaw { void *value; void *d; };   // QSharedPointer layout, returned in memory (r0 = result)
    typedef SharedRaw (*GetModuleFn)(void *self, const QString &name);
    typedef QObject *(*GetObjFn)(void *self);
    void **vt = *reinterpret_cast<void ***>(mm.data());
    const SharedRaw mod = reinterpret_cast<GetModuleFn>(vt[12])(mm.data(), QStringLiteral("info"));
    if (!mod.value) { csTrace("info:no info module"); return; }
    // ponytail: this module reference is kept (never released): the module lives as long as the UI anyway
    void **mvt = *reinterpret_cast<void ***>(mod.value);
    QObject *info = reinterpret_cast<GetObjFn>(mvt[16])(mod.value);
    if (!info) { csTrace("info:no module object"); return; }
    const QMetaObject *mo = info->metaObject();
    fprintf(stderr, "[carscreen] info module: %s\n", mo->className());
    bool ok = false;
    if (mo->indexOfSignal("restartHome()") >= 0)
        ok |= bool(connect(info, SIGNAL(restartHome()), this, SLOT(onRestartHome())));
    if (mo->indexOfSignal("refreshHomeSig()") >= 0)
        ok |= bool(connect(info, SIGNAL(refreshHomeSig()), this, SLOT(onRestartHome())));
    csTrace(ok ? "info:connected" : "info:signals not found");
}

// Like HomeLauncher::restartHomeSlot: drop the view (the framework then calls onCreat, which rebuilds it).
// If onCreat has not come 2 s later, bring the home back ourselves.
void X1HomeActivity::onRestartHome() {
    csTrace("info:restartHome");
    fprintf(stderr, "[carscreen] home: restartHome from the info module\n");
    if (QWidget *w = m_property->getUiObj()) {
        m_property->setUiObj(nullptr);
        w->hide();
        w->deleteLater();   // after the current event: nothing on the stack still uses it
    }
    m_view = nullptr;
    QTimer::singleShot(2000, this, SLOT(checkRecreated()));
}

void X1HomeActivity::checkRecreated() {
    if (m_view) return;
    csTrace("info:recreate (no onCreat from the framework)");
    onCreat();
}

int X1HomeActivity::onDestory() {
    csTrace("activity:destroy");
    fprintf(stderr, "[carscreen] home: destroy (hidden, caches released)\n");
    if (m_view) {
        m_view->hide();
        m_view->releaseCaches();
    }
    return 0;
}

int X1HomeActivity::onStart() {
    csTrace("activity:start");
    fprintf(stderr, "[carscreen] home: start\n");
    if (m_view) m_view->restartIntro();
    return 0;
}

// Another activity (CarPlay...) takes the screen: release the big caches. The head unit has 256 MB and
// ~38 MB were left with our home alone; CarPlay video needs memory (11/12: black screen when coming
// back from CarPlay, suspected out-of-memory kill of the UI).
int X1HomeActivity::onStop() {
    csTrace("activity:stop");
    fprintf(stderr, "[carscreen] home: stop (caches released)\n");
    if (m_view) m_view->releaseCaches();
    return 0;
}

QSharedPointer<ActivityProperty> X1HomeActivity::getProperty() { return m_property; }

#include "x1home.moc"
