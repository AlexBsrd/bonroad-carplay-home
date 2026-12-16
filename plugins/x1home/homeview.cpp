#include "homeview.h"
#include "carnet.h"
#include "ui.h"
#include "carnetview.h"
#include "config.h"
#include "debug.h"
#include "icons.h"
#include "overlays.h"
#include "vehicle.h"

#include <spappframework/activity.h>

#include <QDateTime>
#include <QDebug>
#include <QLocale>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QtMath>
#include <climits>

using namespace Theme;

namespace {
const int kIntroMs = 7600;        // intro + reminder banner lifetime
const int kCarX = 505, kCarY = 168, kCarW = 910;

using Ui::easeOut;
using Ui::frenchDate;
using Ui::frenchMonthYear;
using Ui::km;

int odometer() { return Carnet::instance()->currentKm(); }
} // namespace

// ---- service status, shared by the home reminders and the vehicle page ----
// Due dates come from the logbook: last intervention + interval (carscreen.ini [intervalles]).
QList<ServiceStatus> serviceStatus() {
    QList<ServiceStatus> out;
    Carnet *c = Carnet::instance();
    const int odo = c->currentKm();
    const QDate today = Carnet::today();
    for (const CarnetType &t : Carnet::types()) {
        if (!t.service) continue;
        const QString id = QString::fromLatin1(t.id);
        ServiceStatus s;
        s.id = id;
        s.label = id == QLatin1String("vidange") ? QStringLiteral("Vidange") : QString::fromUtf8(t.label);
        const CarnetEntry *last = c->last(id);
        const QDate fixed = Config::dueDate(id);
        if (!last && !fixed.isValid()) {
            s.unknown = true;
            s.fraction = 0;
            s.due = QStringLiteral("à renseigner");
            out << s;
            continue;
        }
        const int ikm = Config::intervalKm(id, t.intervalKm);
        const int imo = Config::intervalMonths(id, t.intervalMonths);
        QStringList due;
        int remKm = INT_MAX, remDays = INT_MAX;
        if (ikm > 0 && last && last->km > 0 && odo > 0) {
            remKm = last->km + ikm - odo;
            due << QStringLiteral("%1 km").arg(km(qMax(0, remKm)));
            s.fraction = qMin(s.fraction, qreal(remKm) / ikm);
        }
        if (fixed.isValid() || (imo > 0 && last && last->date.isValid())) {
            // a newer intervention in the logbook wins over the fixed date
            QDate d = fixed;
            if (imo > 0 && last && last->date.isValid() && (!d.isValid() || last->date.addMonths(imo) > d))
                d = last->date.addMonths(imo);
            remDays = today.daysTo(d);
            due << frenchMonthYear(d);
            s.fraction = qMin(s.fraction, qreal(remDays / (qMax(imo, 12) * 30.4)));
        }
        s.fraction = qBound<qreal>(0.02, s.fraction, 1);
        s.overdue = remKm <= 0 || remDays <= 0;
        s.soon = s.overdue || remKm <= Config::reminderKm() || remDays <= Config::reminderDays();
        s.due = s.overdue ? QStringLiteral("à faire") : due.join(QStringLiteral(" · "));
        if (s.overdue)
            s.reminder = QStringLiteral("%1 : échéance dépassée").arg(s.label);
        else if (remDays <= Config::reminderDays())
            s.reminder = remDays == 1 ? QStringLiteral("%1 demain").arg(s.label)
                                      : QStringLiteral("%1 dans %2 jours").arg(s.label).arg(remDays);
        else if (remKm <= Config::reminderKm())
            s.reminder = QStringLiteral("%1 dans %2 km").arg(s.label, km(remKm));
        out << s;
    }
    // seasonal tyres
    const int md = today.month() * 100 + today.day();
    if (c->winterTyres() && md >= 401 && md <= 531) {
        ServiceStatus s; s.label = QStringLiteral("Pneus"); s.soon = true; s.reminder = QStringLiteral("Pensez à remonter les pneus été");
        s.due = QString(); s.fraction = 0; out << s;
    } else if (!c->winterTyres() && c->last(QStringLiteral("pneus_ete")) && md >= 1015 && md <= 1215) {
        ServiceStatus s; s.label = QStringLiteral("Pneus"); s.soon = true; s.reminder = QStringLiteral("Pensez aux pneus neige");
        s.due = QString(); s.fraction = 0; out << s;
    }
    return out;
}

// =========================================================================
HomeView::HomeView(QWidget *parent) : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAttribute(Qt::WA_NoSystemBackground);
    Theme::init();

    m_frame = new QTimer(this);
    m_frame->setInterval(16);
    connect(m_frame, SIGNAL(timeout()), this, SLOT(onFrame()));
    m_tick = new QTimer(this);
    m_tick->setInterval(1000);
    connect(m_tick, SIGNAL(timeout()), this, SLOT(onClock()));
    m_tick->start();
    m_ambTimer = new QTimer(this);
    m_ambTimer->setSingleShot(true);
    m_ambTimer->setInterval(3000);
    connect(m_ambTimer, SIGNAL(timeout()), this, SLOT(checkAmbiance()));

    Vehicle *v = Vehicle::instance();
    connect(v, SIGNAL(lightsChanged(bool)), this, SLOT(onLights(bool)));
    connect(v, SIGNAL(metricsChanged()), this, SLOT(onMetrics()));
    connect(v, SIGNAL(alertsChanged()), this, SLOT(onMetrics()));

    m_vehicle = new VehiclePage(this);
    m_vehicle->hide();
    connect(Carnet::instance(), SIGNAL(changed()), this, SLOT(onMetrics()));   // badge, reminders

    RadarView::install(this);
    Toast::install(this);
}

void HomeView::resizeEvent(QResizeEvent *) {
    m_built = false;
    m_vehicle->setGeometry(rect());
}

void HomeView::restartIntro() {
    m_reminders = reminders();
    m_clock.start();
    m_frame->start();
    update();
}

void HomeView::layoutPanels() {
    Vehicle *v = Vehicle::instance();
    const bool oil = v->has(QStringLiteral("oil_c"));
    // always shown: the CAN box sends autonomy and tank ~20 s after start-up ("—" until then); its glass is
    // part of the precomputed background
    const bool trip = true;
    m_top = QRect(48, 28, 1824, 96);
    m_oil = oil ? QRect(48, 172, 330, 200) : QRect();
    m_trip = trip ? QRect(48, oil ? 396 : 172, 330, 176) : QRect();
    m_btnCarPlay = QRect(1572, 172, 300, 120);
    m_btnSettings = QRect(1572, 312, 300, 120);
    m_btnVehicle = QRect(1572, 452, 300, 120);
    m_pill = QRect(760, 632, 400, 60);
    m_banner = QRect(560, 632, 800, 60);
}

bool HomeView::s_noBaked = qgetenv("CARSCREEN_NOBAKED") == "1";
int HomeView::s_rebuilds = 0;

// car at 910 px: from the 1085 px photo when it is embedded (first bake), else the baked 910 px one
static QImage carPicture(bool lightsOn) {
    const QImage src = Theme::asset(lightsOn ? "car_on" : "car_off");
    return src.isNull() ? Theme::car(lightsOn, kCarW) : src.scaledToWidth(kCarW, Qt::SmoothTransformation);
}

// Background, glass and car of the home for the current ambiance. Fast path: the precomputed image
// (assets/baked, made by tools/bake.sh from the compute path below): one JPEG decode, no blur, no
// glass, no car scaling; the car pictures (sweep mask, headlights) are loaded right after the first frame.
void HomeView::rebuild() {
    { char b[64]; snprintf(b, sizeof b, "rebuild:enter size=%dx%d", width(), height()); csTrace(b); }
    ++s_rebuilds;
    const QDateTime now = QDateTime::currentDateTime();
    m_amb = m_forcedAmb >= 0 ? Theme::Ambiance(m_forcedAmb)
                             : Theme::ambianceFor(Vehicle::instance()->lightsOn());
    layoutPanels();
    m_glass.clear();
    m_band = QImage();
    const QString n = QString::fromLatin1(Theme::palette(m_amb).name);
    if (!s_noBaked && m_oil.isNull() && size() == QSize(1920, 720)) {
        const QImage base = Theme::baked(QStringLiteral("home_") + n);
        if (!base.isNull()) {
            m_base = QPixmap::fromImage(base);   // trip panel glass included (always shown with the CAN box)
            m_glass.insert(QStringLiteral("pill"), QPixmap::fromImage(Theme::baked(QStringLiteral("pill_") + n)));
            m_glass.insert(QStringLiteral("banner"), QPixmap::fromImage(Theme::baked(QStringLiteral("banner_") + n)));
            m_frost = QImage();
            m_carMask = QImage();
            m_pxCarOn = QPixmap();
            m_carRect = QRect(kCarX, kCarY, kCarW, 452);
            m_vehicle->setBaked(m_amb);
            QTimer::singleShot(0, this, SLOT(loadCar()));
            m_built = true;
            csTrace(qPrintable(QStringLiteral("rebuild:baked ") + n));
            return;
        }
    }

    csTrace("rebuild:background");
    const QImage bg = Theme::background(m_amb, size()).convertToFormat(QImage::Format_RGB32);
    csTrace("rebuild:frost");
    m_frost = Theme::frost(bg);

    csTrace("rebuild:glass.top");
    m_glass.insert(QStringLiteral("top"), Theme::glassPanel(m_frost, m_top, 48));
    csTrace("rebuild:glass.oil");
    if (!m_oil.isNull()) m_glass.insert(QStringLiteral("oil"), Theme::glassPanel(m_frost, m_oil, 32));
    csTrace("rebuild:glass.trip");
    if (!m_trip.isNull()) m_glass.insert(QStringLiteral("trip"), Theme::glassPanel(m_frost, m_trip, 32));
    csTrace("rebuild:glass.carplay");
    m_glass.insert(QStringLiteral("carplay"), Theme::glassPanel(m_frost, m_btnCarPlay, 32));
    m_glass.insert(QStringLiteral("settings"), Theme::glassPanel(m_frost, m_btnSettings, 32));
    m_glass.insert(QStringLiteral("vehicle"), Theme::glassPanel(m_frost, m_btnVehicle, 32));
    m_glass.insert(QStringLiteral("pill"), Theme::glassPanel(m_frost, m_pill, 30));
    m_glass.insert(QStringLiteral("banner"), Theme::glassPanel(m_frost, m_banner, 30, 0.09));

    csTrace("rebuild:car");
    const QImage carOff = carPicture(false);
    m_carRect = QRect(QPoint(kCarX, kCarY), carOff.size());
    m_carMask = carOff;
    csTrace("rebuild:reflection");
    const QImage refl = Theme::reflection(carOff);
    csTrace("rebuild:shadow");
    QPoint shadowOffset;
    const QImage shadow = Theme::groundShadow(carOff, &shadowOffset);
    csTrace("rebuild:compose");
    QImage base = bg;
    {
        QPainter p(&base);
        if (!shadow.isNull()) p.drawImage(m_carRect.topLeft() + shadowOffset, shadow);
        if (!refl.isNull()) p.drawImage(m_carRect.topLeft(), refl);
        if (!carOff.isNull()) p.drawImage(m_carRect.topLeft(), carOff);
    }
    m_base = QPixmap::fromImage(base);
    m_pxCarOn = QPixmap();
    if (Vehicle::instance()->lightsOn() || m_amb == Night) {   // lit picture only when it is shown
        const QImage carOn = carPicture(true);
        if (!carOn.isNull()) m_pxCarOn = QPixmap::fromImage(carOn);
    }

    csTrace("rebuild:setbg");
    m_vehicle->setBackground(bg, m_frost);   // its glass is built later, see prepare()
    m_built = true;
    csTrace("rebuild:done");
}

// baked path: car pictures after the first frame (headlights from 900 ms, light sweep from 2 s)
void HomeView::loadCar() {
    if (!m_carMask.isNull() || !m_frost.isNull()) return;
    m_carMask = Theme::car(false, kCarW);
    if (!m_carMask.isNull()) m_carRect = QRect(QPoint(kCarX, kCarY), m_carMask.size());
    if (Vehicle::instance()->lightsOn() || m_amb == Night)
        m_pxCarOn = QPixmap::fromImage(Theme::car(true, kCarW));
    csTrace("car:loaded");
}

// tools/bake.sh: compute path for ambiance a, flattened into the images the fast path loads
void HomeView::bake(Theme::Ambiance a, QHash<QString, QImage> &out) {
    const bool was = s_noBaked;
    s_noBaked = true;
    m_forcedAmb = a;
    resize(1920, 720);
    m_built = false;
    rebuild();
    const QString n = QString::fromLatin1(Theme::palette(a).name);
    QImage home = m_base.toImage().convertToFormat(QImage::Format_RGB32);
    {
        QPainter p(&home);
        const char *keys[] = {"top", "trip", "carplay", "settings", "vehicle"};
        const QRect rects[] = {m_top, m_trip, m_btnCarPlay, m_btnSettings, m_btnVehicle};
        for (int i = 0; i < 5; ++i) p.drawPixmap(rects[i].topLeft(), m_glass.value(QString::fromLatin1(keys[i])));
    }
    out.insert(QStringLiteral("home_") + n, home);
    out.insert(QStringLiteral("pill_") + n, m_glass.value(QStringLiteral("pill")).toImage());
    out.insert(QStringLiteral("banner_") + n, m_glass.value(QStringLiteral("banner")).toImage());
    out.insert(QStringLiteral("car_off_910"), carPicture(false));
    out.insert(QStringLiteral("car_on_910"), carPicture(true));
    m_vehicle->bake(n, out);
    m_forcedAmb = -1;
    s_noBaked = was;
    m_built = false;
}

QStringList HomeView::reminders() const {
    QStringList out = Vehicle::instance()->alerts();
    for (const ServiceStatus &s : serviceStatus())
        if (!s.reminder.isEmpty()) out << s.reminder;
    return out;
}

qreal HomeView::anim(int delay, int duration) const {
    if (!m_clock.isValid()) return 1;
    return easeOut(qreal(m_clock.elapsed() - delay) / duration);
}

void HomeView::onFrame() {
    const qint64 t = m_clock.isValid() ? m_clock.elapsed() : kIntroMs + 1;
    if (t > kIntroMs) {
        m_frame->stop();
        QTimer::singleShot(0, m_vehicle, SLOT(prepare()));   // idle: vehicle page glass
    }
    // after the car/panels animations only the bottom banner and pill still move
    if (t > 4700) update(m_banner.united(m_pill).adjusted(0, 0, 0, 24));
    else update();
}

void HomeView::onClock() {
    const QDateTime now = QDateTime::currentDateTime();
    const QString minute = now.toString(QStringLiteral("HH:mm"));
    if (minute == m_shownMinute) return;
    m_shownMinute = minute;
    update(m_top);
}

// An ambiance change (headlights) is applied only if it still holds 3 s later: no flash
// when two signals briefly disagree at start-up
void HomeView::checkAmbiance() {
    if (Theme::ambianceFor(Vehicle::instance()->lightsOn()) != m_amb) {
        m_built = false;
        update();
    }
}

// Lights only matter when they change the ambiance (daytime -> Night); at night it is already
// Night: no rebuild (v10: 2.6 s frozen at every lights change).
void HomeView::onLights(bool) {
    m_ambTimer->start();
}

// New values: repaint only. The background/glass are rebuilt only when a panel appears or
// disappears (range, fuel... change every few seconds while driving).
void HomeView::onMetrics() {
    const QRect oil = m_oil, trip = m_trip;
    layoutPanels();
    if (m_oil != oil || m_trip != trip) m_built = false;
    update();
}

// ---------------------------------------------------------------- painting
void HomeView::paintEvent(QPaintEvent *) {
    ScopedPaint perf_("home");
    static bool first = true;
    if (first) csTrace("home:paint:first");
    if (!m_built) rebuild();
    const int t = m_clock.isValid() ? int(m_clock.elapsed()) : kIntroMs + 1;
    QPainter p(this);
    drawAll(p, t);   // no whole-frame cache: 5.5 MB for rare repaints (memory, CarPlay)
    drawPressed(p);
    if (first) {
        first = false;
        csTrace("home:paint:first:done");
        Vehicle::scheduleCarChannel();
    }
}

void HomeView::drawAll(QPainter &p, int t) {
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    drawCar(p, t);
    drawTopBar(p, anim(100, 800));
    drawLeft(p, t);
    drawButtons(p, t);
    drawBottom(p, t);
    drawVersion(p);
}

#ifndef CARSCREEN_VERSION
#define CARSCREEN_VERSION "dev"
#endif

void HomeView::drawVersion(QPainter &p) {
    p.setPen(QColor(255, 255, 255, 90));
    p.setFont(Theme::font(16));
    p.drawText(QRect(48, 680, 200, 30), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral(CARSCREEN_VERSION));
}

void HomeView::drawPressed(QPainter &p) {
    const QRect r = m_pressed == CarPlay ? m_btnCarPlay : m_pressed == Settings ? m_btnSettings
                  : m_pressed == VehicleBtn ? m_btnVehicle : QRect();
    if (r.isNull()) return;
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 28));
    p.drawRoundedRect(QRectF(r).adjusted(1, 1, -1, -1), 32, 32);
}

void HomeView::drawCar(QPainter &p, int t) {
    // background, shadow, reflection and car in one blit: on boot the car is already in
    // place, like on the boot logo
    p.drawPixmap(0, 0, m_base);
    if (!m_pxCarOn.isNull()) {
        // headlights: on, short flicker, steady (keyframes 0 / 30% / 42% / 60%)
        const qreal x = qBound<qreal>(0, qreal(t - 900) / 1400, 1);
        qreal a;
        if (x < 0.30) a = x / 0.30;
        else if (x < 0.42) a = 1 - (x - 0.30) / 0.12 * 0.65;
        else if (x < 0.60) a = 0.35 + (x - 0.42) / 0.18 * 0.65;
        else a = 1;
        if (a > 0) {
            p.setOpacity(a);
            p.drawPixmap(m_carRect.topLeft(), m_pxCarOn);
            p.setOpacity(1);
        }
    }
    if (m_carMask.isNull()) return;

    // light sweep across the bodywork, clipped to the car's silhouette; only the band's
    // bounding box is rendered (sheared band: x from c-90-0.36h to c+90)
    const qreal s = qreal(t - 2000) / 2600;
    if (s <= 0 || s >= 1) return;
    const int W = m_carMask.width(), H = m_carMask.height();
    const qreal c = -260 + s * (W + 520);
    const QRect r = QRect(QPoint(qFloor(c - 90 - 0.36 * H) - 1, 0), QPoint(qCeil(c + 90) + 1, H - 1))
                        .intersected(QRect(0, 0, W, H));
    if (r.isEmpty()) return;
    if (m_band.width() < r.width() || m_band.height() < H)
        m_band = QImage(qCeil(180 + 0.36 * H) + 4, H, QImage::Format_ARGB32_Premultiplied);
    m_band.fill(Qt::transparent);
    QPainter b(&m_band);
    b.translate(c - r.x(), 0);
    b.shear(-0.36, 0);
    QLinearGradient g(-90, 0, 90, 0);
    g.setColorAt(0, QColor(255, 255, 255, 0));
    g.setColorAt(0.5, QColor(255, 255, 255, int(46 * qSin(s * M_PI))));
    g.setColorAt(1, QColor(255, 255, 255, 0));
    b.fillRect(QRectF(-90, 0, 180, H), g);
    b.resetTransform();
    b.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    b.drawImage(QPoint(0, 0), m_carMask, r);
    b.end();
    p.drawImage(m_carRect.topLeft() + r.topLeft(), m_band, QRect(QPoint(0, 0), r.size()));
}

void HomeView::drawTopBar(QPainter &p, qreal e) {
    if (e <= 0) return;
    p.save();
    p.setOpacity(e);
    p.translate(0, 24 * (1 - e));
    p.drawPixmap(m_top.topLeft(), m_glass.value(QStringLiteral("top")));

    const QDateTime now = QDateTime::currentDateTime();
    // greeting: letter spacing closes in
    const qreal h = anim(500, 1200);
    QFont f = Theme::font(36, Theme::Regular);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 6 * (1 - h));
    p.setFont(f);
    p.setOpacity(e * h);
    p.setPen(kText);
    p.drawText(QRect(m_top.x() + 40, m_top.y(), 700, m_top.height()), Qt::AlignVCenter | Qt::AlignLeft,
               QStringLiteral("%1 %2").arg(now.time().hour() >= 18 || now.time().hour() < 4 ? QStringLiteral("Bonsoir")
                                                                                             : QStringLiteral("Bonjour"),
                                           Config::driver()).trimmed());   // no name by default (carscreen.ini driver=)
    p.setOpacity(e);

    // right side, from the right edge: time, outside temperature, date
    // (no time/date while the head unit clock is unset: it starts at 1970)
    const bool clockSet = now.date().year() >= 2020;
    int x = m_top.right() - 40, w = 0;
    if (clockSet) {
        p.setFont(Theme::font(40, Theme::Light));
        p.setPen(kText);
        const QString time = now.toString(QStringLiteral("HH:mm"));
        w = p.fontMetrics().width(time);
        p.drawText(QRect(x - w, m_top.y(), w, m_top.height()), Qt::AlignVCenter, time);
        x -= w + 36;
    }

    p.setFont(Theme::font(24));
    p.setPen(kText2);
    Vehicle *v = Vehicle::instance();
    if (v->has(QStringLiteral("outside_c"))) {
        // half degrees like the dashboard (the CAN box resolution): "2,5 °C", "4 °C"
        const double oc = v->metric(QStringLiteral("outside_c"));
        const QString temp = QStringLiteral("%1 °C").arg(QLocale(QLocale::French).toString(oc, 'f', qFuzzyCompare(oc + 100, qRound(oc) + 100.0) ? 0 : 1));
        w = p.fontMetrics().width(temp);
        p.drawText(QRect(x - w, m_top.y(), w, m_top.height()), Qt::AlignVCenter, temp);
        x -= w + 8;
        Icons::draw(p, Icons::Thermometer, QRectF(x - 24, m_top.center().y() - 12, 24, 24), kText2);
        x -= 24 + 32;
    }
    if (clockSet) {
        const QString date = frenchDate(now);
        w = p.fontMetrics().width(date);
        p.drawText(QRect(x - w, m_top.y(), w, m_top.height()), Qt::AlignVCenter, date);
    }
    p.restore();
}

void HomeView::drawLeft(QPainter &p, int) {
    Vehicle *v = Vehicle::instance();
    if (!m_oil.isNull()) {
        const qreal e = anim(350, 800);
        if (e > 0) {
            p.save();
            p.setOpacity(e);
            p.translate(0, 24 * (1 - e));
            p.drawPixmap(m_oil.topLeft(), m_glass.value(QStringLiteral("oil")));
            const QRect in = m_oil.adjusted(32, 24, -32, -24);
            p.setPen(kText2);
            QFont cap = Theme::font(18, Theme::Medium);
            cap.setLetterSpacing(QFont::AbsoluteSpacing, 2);
            p.setFont(cap);
            p.drawText(in.x(), in.y() + 18, QStringLiteral("HUILE"));
            const int oil = qRound(v->metric(QStringLiteral("oil_c")));
            p.setPen(kText);
            p.setFont(Theme::font(60, Theme::Light));
            const QString val = QString::number(oil);
            p.drawText(in.x(), in.y() + 92, val);
            const int vw = p.fontMetrics().width(val);
            p.setPen(kText2);
            p.setFont(Theme::font(28, Theme::Light));
            p.drawText(in.x() + vw + 8, in.y() + 92, QStringLiteral("°C"));
            // gauge 50..130 °C
            const QRectF track(in.x(), in.y() + 112, in.width(), 6);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 30));
            p.drawRoundedRect(track, 3, 3);
            const qreal frac = qBound<qreal>(0, (oil - 50) / 80.0, 1);
            p.setBrush(oil > 125 ? kRed : kAccent);
            p.drawRoundedRect(QRectF(track.x(), track.y(), track.width() * frac * e, 6), 3, 3);
            p.setPen(kText2);
            p.setFont(Theme::font(18));
            p.drawText(in.x(), in.y() + 150, oil < 70 ? QStringLiteral("Moteur froid, allure douce")
                                             : oil > 125 ? QStringLiteral("Température élevée")
                                                         : QStringLiteral("Moteur chaud"));
            p.restore();
        }
    }
    if (!m_trip.isNull()) {
        const qreal e = anim(450, 800);
        if (e > 0) {
            p.save();
            p.setOpacity(e);
            p.translate(0, 24 * (1 - e));
            p.drawPixmap(m_trip.topLeft(), m_glass.value(QStringLiteral("trip")));
            struct Row { const char *key; const char *label; QString fmt; } rows[] = {
                {"range_km", "Autonomie", QStringLiteral("%1 km")},
                {"fuel_l", "Réservoir", QStringLiteral("%1 L")},
                {"avg_kmh", "Vitesse moy.", QStringLiteral("%1 km/h")},
            };
            int y = m_trip.y() + 22, shown = 0;
            for (const Row &r : rows) {
                const QString key = QString::fromLatin1(r.key);
                const bool always = key == QLatin1String("range_km") || key == QLatin1String("fuel_l");
                if ((!v->has(key) && !always) || shown == 3) continue;   // the panel holds 3 rows
                ++shown;
                const double val = v->metric(key);
                const QString txt = !v->has(key) ? QStringLiteral("—")
                                  : r.fmt.arg(qRound(val));
                p.setPen(kText2);
                p.setFont(Theme::font(18));
                p.drawText(QRect(m_trip.x() + 32, y, 140, 44), Qt::AlignVCenter | Qt::AlignLeft, QString::fromUtf8(r.label));
                p.setPen(kText);
                p.setFont(Theme::font(30, Theme::Light));
                p.drawText(QRect(m_trip.x() + 150, y, m_trip.width() - 182, 44), Qt::AlignVCenter | Qt::AlignRight, txt);
                y += 46;
            }
            p.restore();
        }
    }
}

void HomeView::drawButton(QPainter &p, const QRect &r, const QString &label, int icon, bool primary, int badge) {
    const QRect chip(r.x() + 28, r.center().y() - 32, 64, 64);
    p.setPen(Qt::NoPen);
    p.setBrush(primary ? kAccent : QColor(255, 255, 255, 36));
    p.drawRoundedRect(chip, 20, 20);
    Icons::draw(p, Icons::Kind(icon), QRectF(chip).adjusted(16, 16, -16, -16), Qt::white);
    p.setPen(kText);
    p.setFont(Theme::font(30, Theme::Medium));
    p.drawText(QRect(chip.right() + 20, r.y(), r.width() - 140, r.height()), Qt::AlignVCenter | Qt::AlignLeft, label);
    if (badge > 0) {
        const QRect b(r.right() - 46, r.y() + 16, 30, 30);
        p.setPen(Qt::NoPen);
        p.setBrush(kAmber);
        p.drawEllipse(b);
        p.setPen(QColor(0x1A, 0x12, 0x06));
        p.setFont(Theme::font(18, Theme::Medium));
        p.drawText(b, Qt::AlignCenter, QString::number(badge));
    }
}

void HomeView::drawButtons(QPainter &p, int) {
    struct B { QRect r; const char *glass; QString label; Icons::Kind icon; bool primary; int delay; Button id; };
    int alerts = Vehicle::instance()->alerts().size();
    for (const ServiceStatus &s : serviceStatus()) if (s.soon) ++alerts;
    const B list[] = {
        {m_btnCarPlay, "carplay", QStringLiteral("CarPlay"), Icons::Play, true, 400, CarPlay},
        {m_btnSettings, "settings", QStringLiteral("Réglages"), Icons::Sliders, false, 500, Settings},
        {m_btnVehicle, "vehicle", QStringLiteral("Véhicule"), Icons::Wrench, false, 600, VehicleBtn},
    };
    for (const B &b : list) {
        const qreal e = anim(b.delay, 800);
        if (e <= 0) continue;
        p.save();
        p.setOpacity(e);
        p.translate(0, 24 * (1 - e));
        p.drawPixmap(b.r.topLeft(), m_glass.value(QString::fromLatin1(b.glass)));
        drawButton(p, b.r, b.label, b.icon, b.primary, b.id == VehicleBtn ? alerts : 0);
        p.restore();
    }
}

void HomeView::drawBottom(QPainter &p, int t) {
    // reminders first (banner), then the CarPlay pill
    const bool hasBanner = !m_reminders.isEmpty();
    const int bannerEnd = 6800;
    if (hasBanner && t < bannerEnd + 400) {
        const qreal in = anim(900, 700);
        const qreal out = 1 - easeOut(qreal(t - bannerEnd) / 400);
        const qreal e = qMin(in, out);
        if (e > 0) {
            p.save();
            p.setOpacity(e);
            p.translate(0, 24 * (1 - in));
            p.drawPixmap(m_banner.topLeft(), m_glass.value(QStringLiteral("banner")));
            Icons::draw(p, Icons::Warning, QRectF(m_banner.x() + 26, m_banner.center().y() - 14, 28, 28), kAmber);
            p.setPen(kText);
            p.setFont(Theme::font(22));
            QString txt = m_reminders.first();
            if (m_reminders.size() > 1) txt += QStringLiteral("  ·  +%1").arg(m_reminders.size() - 1);
            p.drawText(m_banner.adjusted(68, 0, -28, 0), Qt::AlignVCenter | Qt::AlignLeft,
                       p.fontMetrics().elidedText(txt, Qt::ElideRight, m_banner.width() - 96));
            p.restore();
        }
        if (t < bannerEnd) return;
    }
    const int start = hasBanner ? bannerEnd + 200 : 700;
    const qreal e = anim(start, 800);
    if (e <= 0) return;
    p.save();
    p.setOpacity(e);
    p.translate(0, 24 * (1 - e));
    p.drawPixmap(m_pill.topLeft(), m_glass.value(QStringLiteral("pill")));
    p.setPen(kText2);
    p.setFont(Theme::font(20));
    p.drawText(QRect(m_pill.x() + 28, m_pill.y(), 100, m_pill.height()), Qt::AlignVCenter, QStringLiteral("CarPlay"));
    const QRectF track(m_pill.x() + 130, m_pill.center().y() - 2, m_pill.width() - 158, 4);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 36));
    p.drawRoundedRect(track, 2, 2);
    const qreal fill = qBound<qreal>(0, qreal(t - start - 100) / 4000, 1);
    p.setBrush(kAccent);
    p.drawRoundedRect(QRectF(track.x(), track.y(), track.width() * fill, 4), 2, 2);
    p.restore();
    if (fill < 1 && !m_frame->isActive()) m_frame->start();
}

// ------------------------------------------------------------------- input
HomeView::Button HomeView::hit(const QPoint &pt) const {
    if (m_btnCarPlay.contains(pt)) return CarPlay;
    if (m_btnSettings.contains(pt)) return Settings;
    if (m_btnVehicle.contains(pt)) return VehicleBtn;
    if (m_pill.contains(pt)) return Pill;   // the car picture is not a hotspot (people try to spin it)
    return None;
}

void HomeView::mousePressEvent(QMouseEvent *ev) {
    m_pressed = hit(ev->pos());
    if (m_pressed != None) update();
}

void HomeView::mouseReleaseEvent(QMouseEvent *ev) {
    const Button b = hit(ev->pos());
    const Button was = m_pressed;
    m_pressed = None;
    if (was != None) update();
    if (b != None && b == was) activate(b);
}

void HomeView::activate(Button b) {
    QSharedPointer<spappframework::ActivityManager> am = spappframework::ActivityManager::self();
    switch (b) {
    case CarPlay:
    case Pill:
        if (am) am->start(QStringLiteral("carplay"), spappframework::PRESENT_PERIOD_DEFAULT);
        break;
    case Settings:
        if (am) am->start(QStringLiteral("setup"), spappframework::PRESENT_PERIOD_DEFAULT);
        break;
    case VehicleBtn:
        m_vehicle->setGeometry(rect());
        m_vehicle->open();
        break;
    default:
        break;
    }
}

// =========================================================================
// Vehicle page
VehiclePage::VehiclePage(QWidget *parent) : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent);
    m_frame = new QTimer(this);
    m_frame->setInterval(16);
    connect(m_frame, SIGNAL(timeout()), this, SLOT(onFrame()));
    m_carnet = new CarnetPanel(this);
    m_carnet->hide();
    connect(Carnet::instance(), SIGNAL(changed()), this, SLOT(invalidate()));
    connect(Vehicle::instance(), SIGNAL(alertsChanged()), this, SLOT(invalidate()));
}

void VehiclePage::setTab(int tab) {
    m_tab = tab;
    if (tab == 1) {
        m_carnet->setGeometry(0, 124, width(), 568);
        m_carnet->open();
    } else {
        m_carnet->hide();
    }
    m_clock.start();
    m_frame->start();
    update();
}

void VehiclePage::setBackground(const QImage &bg, const QImage &frost) {
    m_bg = bg;
    m_frost = frost;
    m_baked.clear();
    m_ready = false;
    m_dirty = true;
}

// precomputed backgrounds (tools/bake.sh): glass of the header, tabs and panels already in them
void VehiclePage::setBaked(Theme::Ambiance a) {
    m_baked = QString::fromLatin1(Theme::palette(a).name);
    m_bg = m_frost = QImage();
    m_ready = false;
    m_dirty = true;
}

void VehiclePage::prepare() {
    if (m_ready) return;
    if (!m_baked.isEmpty()) {
        ScopedPaint perf_("vehicle.prepare.baked");
        m_bgPix[0] = QPixmap::fromImage(Theme::baked(QStringLiteral("veh0_") + m_baked));
        m_bgPix[1] = QPixmap::fromImage(Theme::baked(QStringLiteral("veh1_") + m_baked));
        delete m_edit;
        m_edit = new ServiceEditView(this, QImage());
        m_edit->setGeometry(rect());
        connect(m_edit, SIGNAL(saved()), this, SLOT(invalidate()));
        connect(m_edit, SIGNAL(saved()), this, SLOT(update()));
        m_ready = true;
        m_dirty = true;
        buildCache();
        return;
    }
    if (m_frost.isNull()) return;
    ScopedPaint perf_("vehicle.prepare");
    m_bgPix[0] = m_bgPix[1] = QPixmap::fromImage(m_bg);
    m_glassLeft = Theme::glassPanel(m_frost, QRect(48, 124, 900, 568), 36);
    m_glassAlert = Theme::glassPanel(m_frost, QRect(972, 124, 900, 190), 36);
    m_glassBack = Theme::glassPanel(m_frost, QRect(48, 28, 72, 72), 36);
    m_glassTabs = Theme::glassPanel(m_frost, QRect(752, 26, 412, 76), 38);
    m_carnet->setFrost(m_frost, QPoint(0, 124));
    delete m_edit;
    m_edit = new ServiceEditView(this, m_frost);
    m_edit->setGeometry(rect());
    connect(m_edit, SIGNAL(saved()), this, SLOT(invalidate()));
    connect(m_edit, SIGNAL(saved()), this, SLOT(update()));
    m_ready = true;
    m_dirty = true;
    buildCache();
}

void VehiclePage::release() {
    hide();
    m_carnet->release();
    delete m_edit;
    m_edit = nullptr;
    m_pxSchedule = m_pxAlerts = QPixmap();
    m_bgPix[0] = m_bgPix[1] = QPixmap();
    m_glassLeft = m_glassAlert = m_glassBack = m_glassTabs = QPixmap();
    m_ready = false;
    m_dirty = true;
}

// tools/bake.sh: the two page backgrounds with their glass (compute path), for ambiance name n
void VehiclePage::bake(const QString &n, QHash<QString, QImage> &out) {
    m_ready = false;
    prepare();
    for (int tab = 0; tab < 2; ++tab) {
        QImage img = m_bg.copy();
        QPainter p(&img);
        p.drawPixmap(48, 28, m_glassBack);
        p.drawPixmap(752, 26, m_glassTabs);
        if (tab == 0) {
            p.drawPixmap(48, 124, m_glassLeft);
            p.drawPixmap(972, 124, m_glassAlert);
        } else {
            m_carnet->paintGlass(p, QPoint(0, 124));
        }
        p.end();
        out.insert(QStringLiteral("veh%1_").arg(tab) + n, img);
    }
}

void HomeView::releaseCaches() {
    m_vehicle->release();   // ~20 MB; rebuilt at idle after the next intro (prepare)
    // the home background too (5.5 MB): reloaded from the precomputed image on the next paint
    m_base = QPixmap();
    m_pxCarOn = QPixmap();
    m_carMask = QImage();
    m_frost = QImage();
    m_glass.clear();
    m_built = false;
}

void VehiclePage::open() {
    prepare();
    if (m_cacheDate != Carnet::today()) m_dirty = true;
    if (m_dirty) buildCache();
    setTab(0);
    show();
    raise();
}

void VehiclePage::onFrame() {
    if (m_clock.elapsed() > 900) m_frame->stop();
    update();
}

void VehiclePage::mouseReleaseEvent(QMouseEvent *ev) {
    if (QRect(28, 8, 300, 112).contains(ev->pos())) hide();
    for (int i = 0; i < 2; ++i)
        if (tabRect(i).contains(ev->pos()) && i != m_tab) setTab(i);
    if (m_tab == 0 && m_edit) {
        for (int i = 0; i < m_rows.size(); ++i) {
            if (!m_rows[i].first.contains(ev->pos())) continue;
            const CarnetType *t = Carnet::type(m_rows[i].second);
            m_edit->setGeometry(rect());
            m_edit->open(m_rows[i].second, QStringLiteral("Rappel : %1").arg(t ? QString::fromUtf8(t->label) : m_rows[i].second));
        }
    }
}

// Everything on the page is static once drawn: render it once into pixmaps (software
// raster, like the logbook cache) so the arrival animation only blits/fades them.
void VehiclePage::buildCache() {
    if (!m_ready) return;
    m_dirty = false;
    m_cacheDate = Carnet::today();
    QImage left(900, 568, QImage::Format_ARGB32_Premultiplied);
    left.fill(Qt::transparent);
    {
        QPainter p(&left);
        p.translate(-48, -124);
        paintSchedule(p);
    }
    m_pxSchedule = QPixmap::fromImage(left);
    QImage alerts(900, 190, QImage::Format_ARGB32_Premultiplied);
    alerts.fill(Qt::transparent);
    {
        QPainter p(&alerts);
        p.translate(-972, -124);
        paintAlerts(p);
    }
    m_pxAlerts = QPixmap::fromImage(alerts);
}

void VehiclePage::paintEvent(QPaintEvent *) {
    ScopedPaint perf_("vehicle");
    if (m_dirty) buildCache();
    QPainter p(this);
    p.drawPixmap(0, 0, m_bgPix[m_tab == 1 ? 1 : 0]);   // background (+ glass when baked)
    paintChrome(p);                                     // header: a few texts, drawn live (no 5.5 MB copy)
    paintTabs(p);
    if (m_tab == 1) return;   // the logbook panel draws itself
    const qreal t = m_clock.isValid() ? m_clock.elapsed() : 1000;
    const qreal e1 = easeOut(t / 600.0), e2 = easeOut((t - 200) / 600.0);
    if (e1 >= 1) {
        p.drawPixmap(48, 124, m_pxSchedule);
    } else if (e1 > 0) {
        p.setOpacity(e1);
        p.drawPixmap(48, 124 + qRound(20 * (1 - e1)), m_pxSchedule);
    }
    p.setOpacity(1);
    if (e2 >= 1) {
        p.drawPixmap(972, 124, m_pxAlerts);
    } else if (e2 > 0) {
        p.setOpacity(e2);
        p.drawPixmap(972, 124 + qRound(20 * (1 - e2)), m_pxAlerts);
    }
}

void VehiclePage::paintChrome(QPainter &p) {
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    // header
    p.drawPixmap(48, 28, m_glassBack);
    Icons::draw(p, Icons::ChevronLeft, QRectF(70, 50, 28, 28), kText);
    p.setPen(kText);
    p.setFont(Theme::font(40, Theme::Medium));
    p.drawText(QRect(146, 28, 600, 72), Qt::AlignVCenter, QStringLiteral("Véhicule"));
    p.setFont(Theme::font(24));
    p.setPen(kText2);
    const int odo = odometer();
    p.drawText(QRect(1100, 28, 772, 72), Qt::AlignVCenter | Qt::AlignRight,
               odo >= 0 ? QStringLiteral("%1 · %2 km").arg(Config::model(), km(odo)) : Config::model());

}

void VehiclePage::paintTabs(QPainter &p) {
    const int tab = m_tab;
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.drawPixmap(752, 26, m_glassTabs);
    const char *tabs[] = {"Entretien", "Carnet"};
    for (int i = 0; i < 2; ++i) {
        const QRect r = tabRect(i);
        if (i == tab) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 46));
            p.drawRoundedRect(r, 30, 30);
        }
        p.setPen(i == tab ? kText : kText2);
        p.setFont(Theme::font(24, i == tab ? Theme::Medium : Theme::Regular));
        p.drawText(r, Qt::AlignCenter, QString::fromUtf8(tabs[i]));
    }
}

void VehiclePage::paintSchedule(QPainter &p) {
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.drawPixmap(48, 124, m_glassLeft);
    QFont cap = Theme::font(22, Theme::Medium);
    cap.setLetterSpacing(QFont::AbsoluteSpacing, 2);
    p.setFont(cap);
    p.setPen(kText2);
    p.drawText(QRect(84, 148, 600, 40), Qt::AlignVCenter, QStringLiteral("ENTRETIEN"));
    p.setFont(Theme::font(18));
    p.drawText(QRect(400, 148, 512, 40), Qt::AlignVCenter | Qt::AlignRight, QStringLiteral("Touchez une ligne pour régler le rappel"));
    const QList<ServiceStatus> list = serviceStatus();
    m_rows.clear();
    const int n = qMax(1, list.size());
    const qreal step = qMin<qreal>(96, 480.0 / n);
    int i = 0;
    for (const ServiceStatus &s : list) {
        const qreal y = 196 + step * (i + 0.5);
        if (!s.id.isEmpty()) m_rows << qMakePair(QRect(60, int(y - step / 2), 870, int(step)), s.id);
        p.setPen(kText);
        p.setFont(Theme::font(26));
        p.drawText(QRectF(84, y - 22, 270, 44), Qt::AlignVCenter, s.label);
        const QRectF track(380, y - 4, 230, 8);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 30));
        p.drawRoundedRect(track, 4, 4);
        p.setBrush(s.soon ? kAmber : kAccent);
        p.drawRoundedRect(QRectF(track.x(), track.y(), track.width() * s.fraction, 8), 4, 4);
        p.setPen(s.soon ? kAmber : kText2);
        p.setFont(Theme::font(22));
        p.drawText(QRectF(620, y - 22, 292, 44), Qt::AlignVCenter | Qt::AlignRight, s.due);
        ++i;
    }
    if (list.isEmpty()) {
        p.setPen(kText2);
        p.setFont(Theme::font(22));
        p.drawText(QRect(84, 220, 820, 120), Qt::TextWordWrap,
                   QStringLiteral("Aucune échéance enregistrée. Elles se règlent dans carscreen.ini."));
    }
}

void VehiclePage::paintAlerts(QPainter &p) {
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    const QStringList alerts = Vehicle::instance()->alerts();
    p.drawPixmap(972, 124, m_glassAlert);
    const QRect chip(1008, 160, 72, 72);
    p.setPen(Qt::NoPen);
    p.setBrush(alerts.isEmpty() ? QColor(255, 255, 255, 26) : QColor(242, 163, 58, 46));
    p.drawRoundedRect(chip, 22, 22);
    Icons::draw(p, alerts.isEmpty() ? Icons::Check : Icons::Warning, QRectF(chip).adjusted(18, 18, -18, -18),
                alerts.isEmpty() ? kText2 : kAmber);
    p.setPen(kText);
    p.setFont(Theme::font(30, Theme::Medium));
    p.drawText(QRect(1108, 150, 740, 50), Qt::AlignVCenter,
               alerts.isEmpty() ? QStringLiteral("Aucune alerte") : alerts.first());
    p.setPen(kText2);
    p.setFont(Theme::font(22));
    p.drawText(QRect(1108, 200, 740, 90), Qt::TextWordWrap,
               alerts.isEmpty() ? QStringLiteral("Les messages du véhicule (niveau d'huile, pneus, freins…) s'afficheront ici.")
                                : QStringList(alerts.mid(1)).join(QStringLiteral("\n")));
}

#include "homeview.moc"
