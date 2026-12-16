// Renders the carscreen screens to PNG with the real UI code (QT_QPA_PLATFORM=offscreen).
#include "homeview.h"
#include "overlays.h"
#include "vehicle.h"
#include "config.h"
#include "carnetview.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>

static void waitMs(int ms) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < ms) QApplication::processEvents(QEventLoop::AllEvents, 5);
}

int main(int argc, char **argv) {
    QApplication app(argc, argv);
    const QString out = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral(".");
    const bool demo = qgetenv("CARSCREEN_DEMO") == "1";
    QDir().mkpath(out);
    Config::ensureDefaults();
    Vehicle *v = Vehicle::instance();
    if (demo) {
        v->setMetric("oil_c", 92); v->setMetric("outside_c", 7);
        v->setMetric("range_km", 540); v->setMetric("avg_l100", 5.4); v->setMetric("avg_kmh", 48);
        v->setMetric("odometer_km", 87450);
    }
    HomeView home;
    home.resize(1920, 720);
    home.restartIntro();
    int last = 0;
    for (int t : {0, 1100, 1600, 2600, 3400, 8200}) {
        waitMs(t - last); last = t;
        home.grab().save(QStringLiteral("%1/home_%2ms.png").arg(out).arg(t, 4, 10, QChar('0')));
    }
    VehiclePage *page = home.findChild<VehiclePage *>();
    if (page) { page->setGeometry(home.rect()); page->open(); waitMs(1000); page->grab().save(out + "/vehicle.png");
        ServiceEditView *ed = page->findChild<ServiceEditView *>();
        if (ed) { ed->open("vidange", QString::fromUtf8("Rappel : Vidange + filtre")); waitMs(100); page->grab().save(out + "/rappel_vidange.png"); ed->hide(); }
        page->setTab(1); waitMs(1000); page->grab().save(out + "/carnet.png");
        AddEntryView *add = page->findChild<AddEntryView *>();
        if (add) { add->setGeometry(page->rect()); add->open(); waitMs(100); page->grab().save(out + "/carnet_ajout.png"); add->hide(); }
        page->hide(); }

    QWidget host; host.resize(1920, 720);
    host.setStyleSheet("background:#20252c");
    VolumeHud hud(&host); hud.setRange(0, 40); hud.setLevel(26); host.show(); waitMs(500);
    host.grab().save(out + "/volume.png");

    GoodbyeView bye; bye.resize(1920, 720); waitMs(2200);
    bye.grab().save(out + "/goodbye.png");
    return 0;
}
