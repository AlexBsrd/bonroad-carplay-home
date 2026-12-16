// Check of X1HomeActivity::connectInfoModule's vtable calls against the REAL libappframework and
// libinfomodule (v2 backup) under qemu-arm: ModuleManager::self() -> [12] getModule("info") ->
// plugin [16] getModuleObj() -> a QObject with the signals restartHome() and refreshHomeSig().
// The module is loaded first with [13] loadModule(path, bool), as the Launcher does at start-up.
#include <spappframework/activity.h>

#include <QCoreApplication>
#include <QMetaObject>
#include <cstdio>

using namespace spappframework;

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QSharedPointer<ModuleManager> mm = ModuleManager::self();
    if (!mm) { fprintf(stderr, "[infotest] no ModuleManager\n"); return 2; }
    struct SharedRaw { void *value; void *d; };
    typedef SharedRaw (*GetModuleFn)(void *self, const QString &name);
    typedef int (*LoadModuleFn)(void *self, const QString &path, bool);
    typedef QObject *(*GetObjFn)(void *self);
    void **vt = *reinterpret_cast<void ***>(mm.data());
    const int loaded = reinterpret_cast<LoadModuleFn>(vt[13])(mm.data(), QStringLiteral("/application/lib/module/default/libinfomodule.so"), true);
    const SharedRaw mod = reinterpret_cast<GetModuleFn>(vt[12])(mm.data(), QStringLiteral("info"));
    fprintf(stderr, "[infotest] loadModule -> %d, getModule(info) -> %p\n", loaded, mod.value);
    if (!mod.value) return 1;
    QObject *info = reinterpret_cast<GetObjFn>((*reinterpret_cast<void ***>(mod.value))[16])(mod.value);
    const QMetaObject *mo = info ? info->metaObject() : nullptr;
    const bool ok = mo && mo->indexOfSignal("restartHome()") >= 0 && mo->indexOfSignal("refreshHomeSig()") >= 0;
    fprintf(stderr, "[infotest] getModuleObj -> %s, restartHome() %d, refreshHomeSig() %d -> %s\n",
            mo ? mo->className() : "null", mo ? mo->indexOfSignal("restartHome()") : -1,
            mo ? mo->indexOfSignal("refreshHomeSig()") : -1, ok ? "OK" : "FAILED");
    return ok ? 0 : 1;
}
