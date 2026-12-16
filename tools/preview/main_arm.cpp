// Renders the carscreen screens to PNG with the real UI code (QT_QPA_PLATFORM=offscreen).
#include "homeview.h"
#include "overlays.h"
#include "vehicle.h"
#include "config.h"
#include "carnetview.h"
#include "canbox.h"
#include "carnet.h"
#include "icons.h"

#include <QFile>
#include <cstdio>

#include <QApplication>
#include <QFileInfo>
#include <QDir>
#include <QElapsedTimer>

// QPixmap layout differs on the head unit (vendor Qt): never use grab()
static QImage grabImg(QWidget *w) { QImage i(w->size(), QImage::Format_ARGB32_Premultiplied); i.fill(Qt::transparent); w->render(&i); return i; }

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
    // BAKE=<dir> : precomputed backgrounds (tools/bake.sh), made by the compute path, lossless PNG
    if (!qgetenv("BAKE").isEmpty()) {
        const QString dir = QString::fromLocal8Bit(qgetenv("BAKE"));
        QDir().mkpath(dir);
        v->setMetric("range_km", 500);   // the trip panel (autonomy / tank) is always there with the CAN box
        HomeView h;
        for (int a : {Theme::Day, Theme::Night}) {   // ambiance = headlights only
            QHash<QString, QImage> out;
            h.bake(Theme::Ambiance(a), out);
            for (auto it = out.constBegin(); it != out.constEnd(); ++it)
                if (!it.value().save(dir + "/" + it.key() + ".png")) { fprintf(stderr, "bake: cannot save %s\n", qPrintable(it.key())); return 1; }
            fprintf(stderr, "bake: %s %d images\n", Theme::palette(Theme::Ambiance(a)).name, out.size());
        }
        return 0;
    }
    // PREVIEW_DATA=1 : car values as the CAN box gives them (docs pictures, tools/doc-captures.sh)
    if (!qgetenv("PREVIEW_DATA").isEmpty()) {
        v->setMetric("range_km", 782); v->setMetric("fuel_l", 51); v->setMetric("outside_c", 6.5);
        v->setMetric("odometer_km", 86487);
    }
    HomeView home;
    home.resize(1920, 720);
    // BOXTEST=1 : frames for 30 s, box.log (NVM copy) must keep growing
    if (!qgetenv("BOXTEST").isEmpty()) {
        const QString p = Config::dir() + "/box.log";
        for (int i = 0; i < 60; ++i) {
            QByteArray fr = QByteArray::fromHex("0000030103955f0151c3003300"); fr[4] = char(0x90 + (i % 9));
            v->onCanFrame(0x35, fr); waitMs(500);
            // the file vanishes under an open descriptor (what the car's NVM does after 12-24 s, 12/12):
            // the next writes must land in a new box.log
            if (i == 20) { QFile::remove(p + ".avant"); QFile::rename(p, p + ".avant"); fprintf(stderr, "[boxtest] box.log deplace\n"); }
            if (i % 10 == 9) fprintf(stderr, "[boxtest] t=%ds box.log %lld octets\n", (i + 1) / 2, QFileInfo(p).size());
        }
        const bool ok = QFileInfo(p).size() > 600;
        fprintf(stderr, "[boxtest] %s : box.log recree et rempli apres le deplacement\n", ok ? "OK" : "FAIL");
        return ok ? 0 : 1;
    }
    // REPLAY=<raw bytes received from the CAN box> : decode self-check + screenshots
    if (!qgetenv("REPLAY").isEmpty()) {
        QFile f(QString::fromLocal8Bit(qgetenv("REPLAY")));
        if (!f.open(QIODevice::ReadOnly)) { fprintf(stderr, "REPLAY: cannot open\n"); return 2; }
        const QByteArray raw = f.readAll();
        int reverseOn = 0, reverseOff = 0, maxFront = 0;
        QObject::connect(v, &Vehicle::reverseChanged, [&](bool on) { on ? ++reverseOn : ++reverseOff; });
        QObject::connect(v, &Vehicle::radarChanged, [&](const QList<int> &f, const QList<int> &) {
            for (int l : f) maxFront = qMax(maxFront, l);
        });
        // 7-byte chunks: frames split across reads, like the firmware's 1-byte reads
        for (int i = 0; i < raw.size(); i += 7)
            CanBox::instance()->feed(reinterpret_cast<const unsigned char *>(raw.constData()) + i, qMin(7, raw.size() - i));
        waitMs(200);   // queued frame signals
        int fails = 0;
        auto check = [&](bool ok, const char *what) { fprintf(stderr, "[replay] %s %s\n", ok ? "OK  " : "FAIL", what); fails += !ok; };
        check(CanBox::instance()->frames() == 216, "216 trames valides");
        check(v->metric("odometer_km") == 86420, "compteur 86 420 km");
        check(v->metric("range_km") == 782, "autonomie 782 km");
        check(v->metric("fuel_l") == 51, "reservoir 51 L");
        check(v->metric("outside_c") == 4.0, "exterieur 4,0 C");
        check(reverseOn == 1 && reverseOff == 1 && !v->reverse(), "marche arriere : 1 entree, 1 sortie");
        check(maxFront == 3, "radars avant (0x23) vus, niveau max 3");
        check(v->frontRadar() == (QList<int>() << 0 << 0 << 1 << 1) && v->rearRadar() == (QList<int>() << 0 << 0 << 0 << 0),
              "fin du flux : avant 0 0 1 1 (0x23 00000101), arriere vide (0x22 00000000)");
        v->onCanFrame(0x23, QByteArray::fromHex("01020304"));
        v->onCanFrame(0x22, QByteArray::fromHex("05060102"));
        check(v->frontRadar() == (QList<int>() << 1 << 2 << 4 << 3) && v->rearRadar() == (QList<int>() << 5 << 6 << 2 << 1),
              "ordre ecran gauche..droite = octets 0 1 3 2 (comme FL_<0><1> FR_<3><2>)");
        check(Carnet::instance()->currentKm() == 86420, "carnet : km courant = compteur");
        int season = -1;
        const int tyres = Carnet::instance()->tyreKm(true, &season);
        check(tyres == 6320 && season == 1820, "pneus neige : 6 320 km dont 1 820 cette saison");
        check(Carnet::instance()->tyreKm(false) == 8100, "pneus ete : 8 100 km (76 500 -> 84 600)");
        // milestone: the odometer reaches 87 000 -> automatic "km" entry dated today, only once
        const int before = Carnet::instance()->entries().size();
        v->onCanFrame(0x35, QByteArray::fromHex("0400030e0395580153d7003300"));   // 0x0153d7 = 86 999 km: nothing
        waitMs(50);
        check(Carnet::instance()->entries().size() == before, "86 999 km : pas de palier");
        v->onCanFrame(0x35, QByteArray::fromHex("0400030e0395580153d8003300"));   // 0x0153d8 = 87 000 km exactly
        v->onCanFrame(0x35, QByteArray::fromHex("0400030e0395580153d9003300"));   // 87 001: no second entry
        waitMs(100);
        const QList<CarnetEntry> es = Carnet::instance()->entries();
        bool milestone = false;
        for (const CarnetEntry &e : es) milestone |= e.type == QLatin1String("km") && e.km == 87000 && e.date == QDate::currentDate();
        check(es.size() == before + 1 && milestone, "carnet : palier 87 000 km ajoute une fois, date du jour");
        Toast *toast = home.findChild<Toast *>();
        check(toast && !toast->isHidden() && toast->testAttribute(Qt::WA_TransparentForMouseEvents),
              "notification du palier affichee, transparente au toucher");
        // end of trip: engine rpm to 0 (0x35 [4..5]) -> goodbye; engine restarted -> gone; headlights byte: nothing
        Goodbye::install();   // done by X1HomeActivity::initServices on the car
        auto goodbye = []() -> QWidget * {
            for (QWidget *w : QApplication::topLevelWidgets()) if (qobject_cast<GoodbyeView *>(w) && w->isVisible()) return w;
            return nullptr; };
        v->onCanFrame(0x35, QByteArray::fromHex("0000030103955f0151c3003300")); waitMs(50);
        check(!goodbye(), "phares eteints (octet 0), moteur au ralenti : pas d'au revoir");
        v->onCanFrame(0x35, QByteArray::fromHex("0000030103955f01519b003300")); waitMs(50);   // 86 427 km (trip from 86 420)
        v->onCanFrame(0x35, QByteArray::fromHex("0000030100005f01519b003300")); waitMs(2200);
        if (QWidget *g = goodbye()) grabImg(g).save(out + "/replay_goodbye.png");
        check(goodbye() != nullptr, "regime 0 (moteur coupe) : ecran au revoir");
        check(v->metric("trip_km") == 7 && v->tripSeconds() < 600, "au revoir : km du trajet (7) et duree depuis le demarrage, pas depuis 1970");
        v->onCanFrame(0x35, QByteArray::fromHex("0000030103965f0151c3003300")); waitMs(100);
        check(!goodbye(), "moteur redemarre : au revoir retire");
        // NVM copy of the frame log (box.log in Config::dir()), written every 2 s
        waitMs(2200);
        { QFile bl(Config::dir() + "/box.log"); bl.open(QIODevice::ReadOnly); const QByteArray all = bl.readAll();
          check(all.contains("=== demarrage") && all.contains(" 0x35 0400030e0395") && all.contains(" 0x23 01020304"),
                "trames copiees en NVM (box.log), avec le temps"); }
        // "update installed" message left by permanent.sh in /tmp/carscreen/notify
        { QDir().mkpath("/tmp/carscreen"); QFile n("/tmp/carscreen/notify"); n.open(QIODevice::WriteOnly);
          n.write("Mise à jour installée\nActive au prochain démarrage de la voiture\n"); n.close(); }
        waitMs(2500);
        check(Toast::lastTitle() == QString::fromUtf8("Mise à jour installée") && !QFile::exists("/tmp/carscreen/notify"),
              "notification de mise a jour (fichier lu puis efface)");
        home.show(); home.restartIntro(); waitMs(9000);
        grabImg(&home).save(out + "/replay_home.png");
        // lights: the box said "on" (0x24 bit 0x02); a late "off" from the firmware signal must not count
        QMetaObject::invokeMethod(v, "onFirmwareLights", Qt::DirectConnection, Q_ARG(bool, false));
        check(v->lightsOn(), "feux : le signal du firmware ne contredit plus le boitier");
        // ambiance: a brief lights off/on (< 3 s) does not rebuild the home; a lasting change does, after 3 s
        const int r0 = HomeView::s_rebuilds;
        v->onCanFrame(0x24, QByteArray::fromHex("0119")); waitMs(500);
        v->onCanFrame(0x24, QByteArray::fromHex("011b")); waitMs(3500);
        check(HomeView::s_rebuilds == r0, "ambiance : aller-retour bref des feux sans reconstruction");
        v->onCanFrame(0x24, QByteArray::fromHex("019f"));
        v->onCanFrame(0x23, QByteArray::fromHex("00000102"));   // front right: outer 1 (red), inner 2
        v->onCanFrame(0x22, QByteArray::fromHex("05060000"));   // rear left: outer 5, inner 6
        waitMs(300);
        RadarView *radar = home.findChild<RadarView *>();
        check(radar && radar->isVisible(), "vue radar affichee en marche arriere");
        if (radar) grabImg(radar).save(out + "/replay_radar.png");
        v->onCanFrame(0x24, QByteArray::fromHex("011b"));
        waitMs(100);
        check(radar && !radar->isVisible(), "vue radar masquee au point mort");
        // frost warning: 2.5 °C -> once; 3.0 again -> no repeat; back to 4.0 -> re-armed; 3.0 -> again
        auto ext = [&](int raw) { QByteArray f = QByteArray::fromHex("0400030e0395580153d9003300"); f[6] = char(raw); v->onCanFrame(0x35, f); waitMs(30); };
        const int n0 = Toast::shown();
        ext(85);   // (85 / 2) - 40 = 2.5 °C
        check(Toast::shown() == n0 + 1 && Toast::lastTitle() == QStringLiteral("Risque de verglas"), "verglas : alerte a 2,5 C");
        waitMs(500);
        grabImg(&home).save(out + "/replay_verglas.png");
        ext(86); ext(85); ext(87);   // 3.0, 2.5, 3.5
        check(Toast::shown() == n0 + 1, "verglas : pas de repetition autour de 3 C");
        ext(88); ext(86);           // 4.0 re-arms, 3.0 warns again
        check(Toast::shown() == n0 + 2, "verglas : re-arme apres 4 C, nouvelle alerte a 3 C");
        Toast::notify(Icons::Check, QStringLiteral("88 000 km"), QStringLiteral("Palier ajouté au carnet d'entretien"));
        waitMs(600);
        grabImg(&home).save(out + "/replay_toast.png");
        check(toast && toast->isVisible() && toast->y() >= 0, "notification descendue en haut de l'ecran");
        waitMs(6000);
        check(toast && !toast->isVisible(), "notification effacee apres ~5,6 s");
        return fails;
    }
    if (qgetenv("PERF") == "1") {   // timing run: real paint loop, see [paint] lines
        home.show(); home.restartIntro(); waitMs(9000);
        VehiclePage *pg = home.findChild<VehiclePage *>();
        pg->setGeometry(home.rect()); pg->open(); waitMs(1500);
        pg->setTab(1); waitMs(1500);
        waitMs(4000);   // car channel starts 15 s after the first frame
        QFile st("/proc/self/status");
        if (st.open(QIODevice::ReadOnly)) for (const QByteArray &l : st.readAll().split('\n'))
            if (l.startsWith("VmRSS") || l.startsWith("VmHWM")) fprintf(stderr, "[mem] %s\n", l.simplified().constData());
        return 0;
    }
    home.restartIntro();
    int last = 0;
    for (int t : {0, 1100, 1600, 2600, 3400, 8200}) {
        waitMs(t - last); last = t;
        grabImg(&home).save(QStringLiteral("%1/home_%2ms.png").arg(out).arg(t, 4, 10, QChar('0')));
    }
    VehiclePage *page = home.findChild<VehiclePage *>();
    if (page) { page->setGeometry(home.rect()); page->open(); waitMs(1000); grabImg(page).save(out + "/vehicle.png");
        ServiceEditView *ed = page->findChild<ServiceEditView *>();
        if (ed) { ed->open("vidange", QString::fromUtf8("Rappel : Vidange + filtre")); waitMs(100); grabImg(page).save(out + "/rappel_vidange.png"); ed->hide(); }
        page->setTab(1); waitMs(1000); grabImg(page).save(out + "/carnet.png");
        AddEntryView *add = page->findChild<AddEntryView *>();
        if (add) { add->setGeometry(page->rect()); add->open(); waitMs(100); grabImg(page).save(out + "/carnet_ajout.png"); add->hide(); }
        // home hidden by CarPlay (onDestory: hide + releaseCaches, the view is kept) then back (onCreat:
        // show + restartIntro): same pictures as before
        home.hide(); home.releaseCaches(); home.show(); home.restartIntro(); waitMs(9000);
        grabImg(&home).save(out + "/home_apres_carplay.png");
        home.releaseCaches(); page->open(); waitMs(1000); grabImg(page).save(out + "/vehicle_apres_release.png");
        page->setTab(1); waitMs(1000); grabImg(page).save(out + "/carnet_apres_release.png");
        page->hide(); }
    // restartHome from the info module (leaving CarPlay): the view is deleted, then a new one is built
    {   HomeView *again = new HomeView; again->resize(1920, 720); again->show(); again->restartIntro(); waitMs(9000);
        delete again; again = new HomeView; again->resize(1920, 720); again->show(); again->restartIntro(); waitMs(9000);
        grabImg(again).save(out + "/home_apres_restart.png"); delete again; }

    QWidget host; host.resize(1920, 720);
    host.setStyleSheet("background:#20252c");
    VolumeHud hud(&host); hud.setRange(0, 40); hud.setLevel(26); host.show(); waitMs(500);
    grabImg(&host).save(out + "/volume.png");

    GoodbyeView bye; bye.resize(1920, 720); waitMs(2200);
    grabImg(&bye).save(out + "/goodbye.png");
    return 0;
}
