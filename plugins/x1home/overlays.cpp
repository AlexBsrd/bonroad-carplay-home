#include "overlays.h"
#include <QPointer>
#include "config.h"
#include "icons.h"
#include "theme.h"
#include "vehicle.h"
#include "carnet.h"
#include "ui.h"
#include "fr_qm.h"
#include "debug.h"

#include <spappframework/activity.h>

#include <QAbstractSlider>
#include <QApplication>
#include <QDebug>
#include <QEvent>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QFile>

using namespace Theme;

static qreal easeOut(qreal x) {
    x = qBound<qreal>(0, x, 1);
    const qreal i = 1 - x;
    return 1 - i * i * i;
}

// ============================================================== volume HUD
VolumeHud::VolumeHud(QWidget *parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    m_frame = new QTimer(this);
    m_frame->setInterval(16);
    connect(m_frame, SIGNAL(timeout()), this, SLOT(onFrame()));
    // right edge of the screen, vertically centred
    const QRect area = parent ? parent->rect() : QRect(0, 0, 1920, 720);
    setGeometry(area.right() - 48 - 84, area.center().y() - 190, 84, 380);
    hide();
}

void VolumeHud::setRange(int min, int max) {
    m_min = min;
    m_max = qMax(min + 1, max);
}

void VolumeHud::setLevel(int value) {
    m_value = value;
    if (!isVisible()) {
        m_shown = value;
        show();
    }
    raise();
    m_since.start();
    m_frame->start();
}

void VolumeHud::onFrame() {
    m_shown += (m_value - m_shown) * 0.35;
    if (m_since.elapsed() > 2400) {
        m_frame->stop();
        hide();
        return;
    }
    update();
}

void VolumeHud::paintEvent(QPaintEvent *) {
    const qreal age = m_since.isValid() ? m_since.elapsed() : 0;
    const qreal in = easeOut(age / 220.0);
    const qreal out = age > 2000 ? 1 - easeOut((age - 2000) / 400.0) : 1;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setOpacity(qMin(in, out));
    p.translate(20 * (1 - in), 0);

    const QRectF cap = QRectF(rect()).adjusted(1, 1, -1, -1);
    QPainterPath path;
    path.addRoundedRect(cap, 42, 42);
    // glass without blur (the screen behind is not ours to read): dark tint + highlights
    p.fillPath(path, QColor(22, 26, 32, 205));
    QLinearGradient hl(0, 0, 0, 60);
    hl.setColorAt(0, QColor(255, 255, 255, 36));
    hl.setColorAt(1, QColor(255, 255, 255, 0));
    p.fillPath(path, hl);

    // level, filling from the bottom
    const qreal frac = qBound<qreal>(0, (m_shown - m_min) / (m_max - m_min), 1);
    const QRectF track = cap.adjusted(10, 10, -10, -84);
    QPainterPath trackPath;
    trackPath.addRoundedRect(track, 32, 32);
    p.fillPath(trackPath, QColor(255, 255, 255, 30));
    p.save();
    p.setClipPath(trackPath);
    p.fillRect(QRectF(track.x(), track.bottom() - track.height() * frac, track.width(), track.height() * frac),
               QColor(244, 247, 250, 235));
    p.restore();

    QLinearGradient border(0, 0, 0, height());
    border.setColorAt(0, QColor(255, 255, 255, 110));
    border.setColorAt(1, QColor(255, 255, 255, 40));
    p.setPen(QPen(QBrush(border), 1.2));
    p.drawPath(path);

    const bool mute = m_value <= m_min;
    Icons::draw(p, mute ? Icons::VolumeMute : Icons::Volume, QRectF(cap.center().x() - 16, cap.bottom() - 62, 32, 32), kText);
    p.setPen(kText2);
    p.setFont(Theme::font(18, Theme::Medium));
    p.drawText(QRectF(cap.x(), cap.bottom() - 30, cap.width(), 24), Qt::AlignCenter,
               mute ? QStringLiteral("Muet") : QString::number(m_value));
}

void VolumeHook::install() {
    static VolumeHook *h = nullptr;
    if (!h) h = new VolumeHook(qApp);
}

VolumeHook::VolumeHook(QObject *parent) : QObject(parent) {
    qApp->installEventFilter(this);
}

bool VolumeHook::eventFilter(QObject *o, QEvent *e) {
    if (e->type() == QEvent::Show && o->isWidgetType()
        && qstrcmp(o->metaObject()->className(), "ComVolumeView") == 0) {
        QWidget *w = static_cast<QWidget *>(o);
        if (w != m_stock) hook(w);
        if (m_hud) {
            // keep the stock popup working (timers, knob) but out of sight
            w->move(-4000, -4000);
            QAbstractSlider *s = w->findChild<QAbstractSlider *>();
            if (s) m_hud->setLevel(s->value());
        }
    }
    return false;
}

void VolumeHook::hook(QWidget *stock) {
    m_stock = stock;
    QAbstractSlider *slider = stock->findChild<QAbstractSlider *>();
    QWidget *host = stock->isWindow() ? nullptr : stock->window();
    qDebug() << "[carscreen] volume popup" << stock << "slider" << slider << "host" << host;
    if (!slider || !host) return;   // unknown layout: leave the stock popup alone
    if (!m_hud || m_hud->parentWidget() != host) {
        delete m_hud;
        m_hud = new VolumeHud(host);
    }
    m_hud->setRange(slider->minimum(), slider->maximum());
    connect(slider, SIGNAL(valueChanged(int)), m_hud, SLOT(setLevel(int)), Qt::UniqueConnection);
}

// ================================================================ goodbye
static const int kGoodbyeMs = 10000;
// Shown when the engine stops (0x35), on the top layer (over CarPlay). Taking the key out then cuts the
// power at once (12/12): no fade to black; if the contact stays on, it goes away after 10 s or on a touch.
GoodbyeView::GoodbyeView(QWidget *parent)
    : QWidget(parent, parent ? Qt::Widget : Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint) {
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_OpaquePaintEvent);
    QRect r = spappframework::UIManager::getDeskTopRect();
    if (r.isEmpty()) r = QRect(0, 0, 1920, 720);
    setGeometry(r);
    Theme::init();
    m_bg = Theme::background(Theme::Night, r.size());
    m_carOn = Theme::car(true, 910);
    m_carOff = Theme::car(false, 910);
    m_refl = Theme::reflection(m_carOff);
    m_shadow = Theme::groundShadow(m_carOff, &m_shadowOffset);

    const int min = qMax<qint64>(1, Vehicle::instance()->tripSeconds() / 60);
    QString dur = min >= 60 ? QStringLiteral("%1 h %2").arg(min / 60).arg(min % 60, 2, 10, QChar('0'))
                            : QStringLiteral("%1 min").arg(min);
    QStringList parts;
    parts << QStringLiteral("Trajet de %1").arg(dur);
    Vehicle *v = Vehicle::instance();
    if (v->metric(QStringLiteral("trip_km")) >= 1) parts << QStringLiteral("%1 km").arg(qRound(v->metric(QStringLiteral("trip_km"))));
    m_summary = parts.join(QStringLiteral("  ·  "));

    m_frame = new QTimer(this);
    m_frame->setInterval(16);
    connect(m_frame, SIGNAL(timeout()), this, SLOT(onFrame()));
    m_clock.start();
    m_frame->start();
    QTimer::singleShot(kGoodbyeMs, this, SLOT(close()));
}

void GoodbyeView::onFrame() {
    if (m_clock.elapsed() > 1800) m_frame->stop();   // animation over: static picture
    update();
}

void GoodbyeView::mousePressEvent(QMouseEvent *) {
    close();
}

void GoodbyeView::paintEvent(QPaintEvent *) {
    const qreal t = m_clock.elapsed();
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.drawImage(0, 0, m_bg);
    const QPoint car(505, 168);
    p.drawImage(car + m_shadowOffset, m_shadow);
    p.drawImage(car, m_refl);
    p.drawImage(car, m_carOff);
    // headlights fade out
    const qreal lights = 1 - easeOut((t - 700) / 900.0);
    if (lights > 0) {
        p.setOpacity(lights);
        p.drawImage(car, m_carOn);
        p.setOpacity(1);
    }
    const qreal e = easeOut((t - 300) / 900.0);
    p.setOpacity(e);
    p.setPen(kText);
    p.setFont(Theme::font(48, Theme::Light));
    p.drawText(QRect(0, 40, width(), 80), Qt::AlignCenter, QStringLiteral("Au revoir %1").arg(Config::driver()).trimmed());
    const qreal e2 = easeOut((t - 700) / 900.0);
    p.setOpacity(e2);
    p.setPen(kText2);
    p.setFont(Theme::font(26));
    p.drawText(QRect(0, 112, width(), 50), Qt::AlignCenter, m_summary);
    p.setOpacity(1);
}

void Goodbye::install() {
    static Goodbye *g = nullptr;
    if (!g) g = new Goodbye(qApp);
}

Goodbye::Goodbye(QObject *parent) : QObject(parent) {
    connect(Vehicle::instance(), SIGNAL(accChanged(bool)), this, SLOT(onAcc(bool)));
    // end of trip = engine stopped: rpm to 0 (0x35 [4..5]; v22 used [0], which is the headlights). The engine is
    // always running when the screen starts (12/12). Auto start/stop is rare: the restart takes it away.
    connect(Vehicle::instance(), SIGNAL(engineChanged(bool)), this, SLOT(onAcc(bool)));
}

void Goodbye::onAcc(bool on) {
    if (!on) {
        if (m_view) return;   // already shown (engine then contact off)
        csTrace("goodbye:show");
        m_view = new GoodbyeView(spappframework::UIManager::getUIHerarchy(spappframework::UI_HERARCHY_TOP));
        m_view->show();
        m_view->raise();
    } else if (m_view) {
        m_view->close();      // deleted later (WA_DeleteOnClose): forget it now, a new stop shows a new one
        m_view = nullptr;
    }
}

// ============================================================ translation
void FrenchFix::install() {
    static FrenchFix *f = nullptr;
    if (!f) f = new FrenchFix(qApp);
}

FrenchFix::FrenchFix(QObject *parent) : QObject(parent) {
    m_loaded = m_tr.load(fr_qm, int(sizeof(fr_qm)));
    qDebug() << "[carscreen] French catalogue loaded:" << m_loaded;
    qApp->installEventFilter(this);
    apply();
}

bool FrenchFix::eventFilter(QObject *o, QEvent *e) {
    if (o == qApp && e->type() == QEvent::LanguageChange && !m_busy)
        QTimer::singleShot(0, this, SLOT(apply()));   // stock language switched: re-check later
    return false;
}

void FrenchFix::apply() {
    if (!m_loaded || m_busy) return;
    m_busy = true;
    // Is the stock French catalogue active? Ask it without ours in the way.
    if (m_active) QCoreApplication::removeTranslator(&m_tr);
    const bool french = QCoreApplication::translate("ComBar", "HOME") == QStringLiteral("Accueil");
    if (french) QCoreApplication::installTranslator(&m_tr);   // last installed is searched first
    m_active = french;
    m_busy = false;
}

#include "overlays.moc"

// ============================================================ RadarView
void RadarView::install(QWidget *fallbackParent) {
    static QPointer<RadarView> r;   // reinstalled if it went away with its fallback parent (home view deleted)
    if (r) return;
    QWidget *top = spappframework::UIManager::getUIHerarchy(spappframework::UI_HERARCHY_TOP);
    r = new RadarView(top ? top : fallbackParent);
    fprintf(stderr, "[carscreen] radar view on the %s layer\n", top ? "top (0)" : "home");
    Vehicle *v = Vehicle::instance();
    connect(v, SIGNAL(reverseChanged(bool)), r, SLOT(onReverse(bool)));
    connect(v, SIGNAL(radarChanged(QList<int>,QList<int>)), r, SLOT(refresh()));
}

RadarView::RadarView(QWidget *parent) : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent);
    hide();
}

void RadarView::onReverse(bool on) {
    if (on) {
        // our X1 top view (assets/home/car_top.png, nose up) if embedded, else the firmware's
        if (m_car.isNull()) m_car = Theme::asset("car_top");
        if (m_car.isNull()) m_car = QImage(QStringLiteral(":/image/car_0.png"));
        setGeometry(spappframework::UIManager::getDeskTopRect());
        show();
        raise();
        update();
    } else {
        hide();
    }
}

static QColor levelColor(int level) {
    if (level <= 2) return QColor(0xFF, 0x4D, 0x3D);      // stop / very close
    if (level <= 4) return Theme::kAmber;
    return QColor(0x4C, 0xD9, 0x64);
}

// 4 sensors left to right, 6 bands each, around the car's rear (or front) centre
void RadarView::drawSensors(QPainter &p, const QPointF &c, const QList<int> &levels, bool rear) {
    const qreal r0 = 62, step = 25, w = 17;
    for (int s = 0; s < 4 && s < levels.size(); ++s) {
        const int lv = levels[s];
        for (int k = 1; k <= 6; ++k) {
            const qreal r = r0 + (k - 1) * step;
            const bool on = lv > 0 && k <= lv;
            p.setPen(QPen(on ? levelColor(lv) : QColor(255, 255, 255, 22), w, Qt::SolidLine, Qt::FlatCap));
            const QRectF box(c.x() - r, c.y() - r, 2 * r, 2 * r);
            // Qt degrees, counter-clockwise from 3 o'clock. Rear: 200..340 (below the car), front:
            // 160..20 (above), sensor 0 = left on screen
            const qreal start = rear ? 200 + s * 35 + 2 : 160 - s * 35 - 2;
            const qreal span = rear ? 31 : -31;
            p.drawArc(box, int(start * 16), int(span * 16));
        }
    }
}

void RadarView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    QLinearGradient bg(0, 0, 0, height());
    bg.setColorAt(0, QColor(0x10, 0x13, 0x18));
    bg.setColorAt(1, QColor(0x05, 0x06, 0x08));
    p.fillRect(rect(), bg);

    Vehicle *v = Vehicle::instance();
    const QList<int> rear = v->rearRadar(), front = v->frontRadar();
    // car, nose up, centred; sensors fan out from its bumpers
    // X1 E84: 4454 x 1798 mm (ratio 0.40); front and rear fans need ~200 px each
    const QRectF car(width() / 2.0 - 52, 232, 104, 256);
    if (!m_car.isNull()) {
        QRectF r(0, 0, car.height() * m_car.width() / qreal(m_car.height()), car.height());   // keep its proportions
        r.moveCenter(car.center());
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.drawImage(r, m_car);
    } else {
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, 40));
        p.drawRoundedRect(car, 48, 48);
        p.setBrush(QColor(255, 255, 255, 25));
        p.drawRoundedRect(car.adjusted(18, 70, -18, -150), 18, 18);   // windscreen + roof
    }
    drawSensors(p, QPointF(car.center().x(), car.bottom() - 26), rear, true);
    drawSensors(p, QPointF(car.center().x(), car.top() + 26), front, false);

    // left: title and closest obstacle (front or rear)
    int closest = 0;
    bool atFront = false;
    for (int l : rear) if (l > 0 && (!closest || l < closest)) closest = l;
    for (int l : front) if (l > 0 && (!closest || l < closest)) { closest = l; atFront = true; }
    p.setPen(Theme::kText);
    p.setFont(Theme::font(44, Theme::Medium));
    p.drawText(QRect(96, 90, 600, 60), Qt::AlignVCenter, QStringLiteral("Marche arrière"));
    p.setFont(Theme::font(26));
    p.setPen(Theme::kText2);
    p.drawText(QRect(96, 156, 600, 40), Qt::AlignVCenter, QStringLiteral("Radars de stationnement"));
    if (closest) {
        p.setPen(levelColor(closest));
        p.setFont(Theme::font(64, Theme::Light));
        p.drawText(QRect(96, 300, 700, 90), Qt::AlignVCenter,
                   closest == 1 ? QStringLiteral("STOP") : closest <= 2 ? QStringLiteral("Très proche")
                   : closest <= 4 ? QStringLiteral("Proche") : QStringLiteral("Obstacle"));
        p.setPen(Theme::kText2);
        p.setFont(Theme::font(28));
        p.drawText(QRect(96, 390, 700, 50), Qt::AlignVCenter, atFront ? QStringLiteral("à l'avant") : QStringLiteral("à l'arrière"));
    }
}

// ============================================================ Toast
static QPointer<Toast> s_toast;
static const int kToastW = 760, kToastH = 104, kToastY = 22, kToastMs = 5000, kSlideMs = 320;

void Toast::install(QWidget *fallbackParent) {
    if (s_toast) return;
    QWidget *top = spappframework::UIManager::getUIHerarchy(spappframework::UI_HERARCHY_TOP);
    s_toast = new Toast(top ? top : fallbackParent);
    connect(Carnet::instance(), SIGNAL(milestone(int)), s_toast, SLOT(onMilestone(int)));
    connect(Vehicle::instance(), SIGNAL(metricsChanged()), s_toast, SLOT(onMetrics()));
    // messages from the key scripts (permanent.sh: "update installed"): /tmp/carscreen/notify = title\ntext
    QTimer *poll = new QTimer(s_toast);
    connect(poll, SIGNAL(timeout()), s_toast, SLOT(checkNotifyFile()));
    poll->start(2000);
}

void Toast::checkNotifyFile() {
    QFile f(QStringLiteral("/tmp/carscreen/notify"));
    if (!f.exists() || !f.open(QIODevice::ReadOnly)) return;
    const QStringList l = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
    f.close();
    f.remove();
    notify(Icons::Check, l.value(0), l.value(1));
}

// Like the dashboard: outside temperature at 3 °C or less -> frost warning, once; again only after it
// has been back to 4 °C or more (no repeat while it hovers around 3 °C). Also at start-up when cold.
void Toast::onMetrics() {
    Vehicle *v = Vehicle::instance();
    if (!v->has(QStringLiteral("outside_c"))) return;
    const double t = v->metric(QStringLiteral("outside_c"));
    if (!m_frostWarned && t <= 3.0) {
        m_frostWarned = true;
        notify(Icons::Snowflake, QStringLiteral("Risque de verglas"),
               QStringLiteral("Température extérieure : %1 °C").arg(QLocale(QLocale::French).toString(t, 'f', 1)));
    } else if (m_frostWarned && t >= 4.0) {
        m_frostWarned = false;
    }
}

Toast::Toast(QWidget *parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);   // never steals a touch from CarPlay or the home
    m_frame = new QTimer(this);
    m_frame->setInterval(16);
    connect(m_frame, SIGNAL(timeout()), this, SLOT(onFrame()));
    hide();
}

static int s_shown = 0;
int Toast::shown() { return s_shown; }
QString Toast::lastTitle() { return s_toast ? s_toast->m_title : QString(); }

void Toast::notify(int icon, const QString &title, const QString &text) {
    if (!s_toast) return;
    ++s_shown;
    fprintf(stderr, "[toast] %s | %s\n", qPrintable(title), qPrintable(text));
    s_toast->m_icon = icon;
    s_toast->m_title = title;
    s_toast->m_text = text;
    s_toast->m_clock.start();
    s_toast->m_frame->start();
    s_toast->onFrame();
    s_toast->show();
    s_toast->raise();
}

void Toast::onMilestone(int km) {
    notify(Icons::Check, QStringLiteral("%1 km").arg(Ui::km(km)), QStringLiteral("Palier ajouté au carnet d'entretien"));
}

// slide down, stay, slide up: only the position changes (the content is painted once per move)
void Toast::onFrame() {
    const int t = int(m_clock.elapsed());
    const QRect desk = spappframework::UIManager::getDeskTopRect();
    qreal e = 1;
    if (t < kSlideMs) e = Ui::easeOut(qreal(t) / kSlideMs);
    else if (t > kSlideMs + kToastMs) e = 1 - Ui::easeOut(qreal(t - kSlideMs - kToastMs) / kSlideMs);
    if (t > 2 * kSlideMs + kToastMs) { m_frame->stop(); hide(); return; }
    const int y = kToastY - int((kToastH + kToastY) * (1 - e));
    setGeometry(desk.x() + (desk.width() - kToastW) / 2, desk.y() + y, kToastW, kToastH);
    if (t > kSlideMs && t <= kSlideMs + kToastMs) m_frame->setInterval(250);   // resting: barely any work
    else m_frame->setInterval(16);
}

void Toast::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    Theme::plainPanel(p, rect().adjusted(1, 1, -1, -1), 30);
    const QRect chip(26, (height() - 60) / 2, 60, 60);
    p.setPen(Qt::NoPen);
    p.setBrush(Theme::kAccent);
    p.drawRoundedRect(chip, 18, 18);
    Icons::draw(p, Icons::Kind(m_icon), QRectF(chip).adjusted(15, 15, -15, -15), Qt::white);
    p.setPen(Theme::kText);
    p.setFont(Theme::font(34, Theme::Medium));
    p.drawText(QRect(110, 14, width() - 130, 44), Qt::AlignLeft | Qt::AlignVCenter, m_title);
    p.setPen(Theme::kText2);
    p.setFont(Theme::font(22));
    p.drawText(QRect(110, 56, width() - 130, 32), Qt::AlignLeft | Qt::AlignVCenter, m_text);
}
