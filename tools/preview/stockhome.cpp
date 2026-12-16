// Renders the STOCK home (lib/activity/default/libhomelauncher.so of the v2 backup) with the real
// libappframework under qemu-arm, offscreen: the "before" pictures of the docs, nothing on the car.
//   stockhome <libhomelauncher.so> <out.png> [wait_ms]
#include <spappframework/activity.h>

#include <QApplication>
#include <QElapsedTimer>
#include <QPixmap>
#include <QPluginLoader>
#include <QWidget>
#include <cstdio>

using namespace spappframework;

static void waitMs(int ms) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) QApplication::processEvents(QEventLoop::AllEvents, 20);
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    if (argc < 3) { fprintf(stderr, "usage: stockhome <libhomelauncher.so> <out.png> [wait_ms]\n"); return 2; }
    QPluginLoader loader(QString::fromLocal8Bit(argv[1]));
    QObject *plugin = loader.instance();
    if (!plugin) { fprintf(stderr, "[stockhome] load: %s\n", qPrintable(loader.errorString())); return 1; }
    Activity *act = qobject_cast<Activity *>(plugin);
    if (!act) { fprintf(stderr, "[stockhome] not an activity/0.1 plugin\n"); return 1; }
    QSharedPointer<ActivityProperty> prop = act->getProperty();
    fprintf(stderr, "[stockhome] property %p, onCreat...\n", static_cast<void *>(prop.data()));
    act->onCreat();
    QWidget *w = prop ? prop->getUiObj() : nullptr;
    if (!w) { fprintf(stderr, "[stockhome] no UI object after onCreat\n"); return 1; }
    QWidget *top = w->window();
    top->resize(1920, 720);
    top->show();
    act->onStart();
    waitMs(argc > 3 ? atoi(argv[3]) : 3000);
    const bool ok = top->grab().save(QString::fromLocal8Bit(argv[2]));
    fprintf(stderr, "[stockhome] %s %dx%d -> %s\n", top->metaObject()->className(), top->width(), top->height(),
            ok ? argv[2] : "save failed");
    return ok ? 0 : 1;
}
