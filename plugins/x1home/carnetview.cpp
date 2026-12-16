#include "carnetview.h"
#include "debug.h"
#include "carnet.h"
#include "config.h"
#include "icons.h"
#include "theme.h"
#include "ui.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QtMath>

using namespace Theme;
using Ui::easeOut;
using Ui::km;

static QColor typeColor(const QString &t) {
    if (t == QLatin1String("vidange")) return QColor(0xE8, 0xB0, 0x4A);
    if (t.startsWith(QLatin1String("pneus_neige"))) return QColor(0x8E, 0xC5, 0xFF);
    if (t.startsWith(QLatin1String("pneus_ete"))) return QColor(0xFF, 0xC0, 0x6B);
    if (t.startsWith(QLatin1String("plaquettes")) || t == QLatin1String("liquide_frein")) return QColor(0xFF, 0x8A, 0x7A);
    if (t == QLatin1String("controle_technique")) return QColor(0x9A, 0xE6, 0xB4);
    if (t == QLatin1String("pare_brise")) return QColor(0xB9, 0xC8, 0xFF);
    return kText2;
}

static void caption(QPainter &p, const QRect &r, const QString &text) {
    QFont f = Theme::font(18, Theme::Medium);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 2);
    p.setFont(f);
    p.setPen(kText2);
    p.drawText(r, Qt::AlignLeft | Qt::AlignTop, text.toUpper());
}

// ============================================================ CarnetPanel
CarnetPanel::CarnetPanel(QWidget *parent) : QWidget(parent) {
    m_frame = new QTimer(this);
    m_frame->setInterval(16);
    connect(m_frame, SIGNAL(timeout()), this, SLOT(onFrame()));
    connect(Carnet::instance(), SIGNAL(changed()), this, SLOT(onChanged()));
    m_add = new AddEntryView(parentWidget(), QImage());
    m_add->hide();
}

void CarnetPanel::setFrost(const QImage &frost, const QPoint &origin) {
    m_frost = frost;
    for (int i = 0; i < 3; ++i)
        m_cards[i] = Theme::glassPanel(frost, QRect(origin + QPoint(48, i * 194), QSize(372, 176)), 32);
    m_timeline = Theme::glassPanel(frost, timelineRect().translated(origin), 36);
    delete m_add;
    m_add = new AddEntryView(parentWidget(), frost);
    m_add->hide();
}

void CarnetPanel::paintGlass(QPainter &p, const QPoint &origin) const {
    for (int i = 0; i < 3; ++i) p.drawPixmap(origin + QPoint(48, i * 194), m_cards[i]);
    p.drawPixmap(origin + timelineRect().topLeft(), m_timeline);
}

void CarnetPanel::release() {
    hide();
    invalidate();
    for (QPixmap &c : m_cards) c = QPixmap();
    m_timeline = QPixmap();
    m_frost = QImage();
    delete m_add;
    m_add = new AddEntryView(parentWidget(), QImage());
    m_add->hide();
}

void CarnetPanel::open() {
    m_scroll = 0;
    invalidate();
    m_clock.start();
    m_frame->start();
    show();
}

void CarnetPanel::onChanged() {
    invalidate();
    if (!m_frame->isActive()) QTimer::singleShot(0, this, SLOT(buildCache()));
    update();
}

void CarnetPanel::onFrame() {
    if (m_clock.elapsed() > 900) {
        m_frame->stop();
        buildCache();          // intro done: switch to the cached, copy-only path
    }
    update();
}

void CarnetPanel::resizeEvent(QResizeEvent *) { invalidate(); }

int CarnetPanel::contentHeight() const {
    int h = 0;
    for (const CarnetEntry &e : Carnet::instance()->entries()) h += e.type == QLatin1String("km") ? 52 : 78;
    return h;
}

void CarnetPanel::invalidate() {
    m_cached = false;
    m_static = QPixmap();
    m_rowsImg = QPixmap();
    setAttribute(Qt::WA_OpaquePaintEvent, false);
}

// After the intro the panel is static except for scrolling: pre-compose the page
// background + cards + timeline glass into one opaque image, and every row into a
// tall strip. A scroll step is then two plain image copies (software rendering).
void CarnetPanel::buildCache() {
    if (m_frame->isActive() || !isVisible() || width() < 1 || height() < 1) return;
    QImage st(size(), QImage::Format_RGB32);
    st.fill(Qt::black);
    {
        QPainter sp(&st);
        if (QWidget *pw = parentWidget())
            pw->render(&sp, QPoint(0, 0), QRegion(geometry()), QWidget::DrawWindowBackground);
        sp.setRenderHint(QPainter::Antialiasing);
        sp.setRenderHint(QPainter::TextAntialiasing);
        paintStatic(sp, 1e9);
    }
    m_static = QPixmap::fromImage(st);
    const QRect list = listRect();
    const int h = qMax(1, contentHeight());
    QImage rows(list.width(), h, QImage::Format_ARGB32_Premultiplied);
    rows.fill(Qt::transparent);
    {
        QPainter rp(&rows);
        rp.setRenderHint(QPainter::Antialiasing);
        rp.setRenderHint(QPainter::TextAntialiasing);
        paintRows(rp, 0, 0, list.width(), 0, h);
    }
    m_rowsImg = QPixmap::fromImage(rows);
    m_cached = true;
    setAttribute(Qt::WA_OpaquePaintEvent, true);
}

void CarnetPanel::paintEvent(QPaintEvent *) {
    ScopedPaint perf_(m_cached ? "carnet.cached" : "carnet.intro");
    QPainter p(this);
    const QRect list = listRect();
    if (m_cached) {
        p.drawPixmap(0, 0, m_static);
        p.setClipRect(list);
        p.drawPixmap(list.x(), list.y() - int(m_scroll), m_rowsImg);
        return;
    }
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    const qreal t = m_clock.isValid() ? m_clock.elapsed() : 1000;
    paintStatic(p, t);
    const qreal e = easeOut((t - 150) / 600.0);
    p.save();
    p.setOpacity(e);
    p.translate(0, 20 * (1 - e));
    p.setClipRect(list);
    paintRows(p, list.x(), list.y() - int(m_scroll), list.width(), list.y(), list.bottom());
    p.restore();
}

void CarnetPanel::paintStatic(QPainter &p, qreal t) {
    Carnet *c = Carnet::instance();
    const int odo = c->currentKm();

    // ---- summary cards
    for (int i = 0; i < 3; ++i) {
        const qreal e = easeOut((t - i * 70) / 600.0);
        const QRect r(48, i * 194, 372, 176);
        p.save();
        p.setOpacity(e);
        p.translate(0, 20 * (1 - e));
        p.drawPixmap(r.topLeft(), m_cards[i]);
        const QRect in = r.adjusted(28, 22, -28, -20);
        QString big, small;
        if (i == 0) {
            caption(p, in, QStringLiteral("Compteur"));
            big = QStringLiteral("%1 km").arg(km(odo));
            const double pace = c->kmPerDay();
            small = pace > 1 ? QStringLiteral("≈ 1 000 km toutes les %1").arg(1000 / pace >= 14
                                   ? QStringLiteral("%1 semaines").arg(qRound(1000 / pace / 7))
                                   : QStringLiteral("%1 jours").arg(qRound(1000 / pace)))
                             : QStringLiteral("Rythme inconnu");
        } else if (i == 1) {
            caption(p, in, QStringLiteral("Pneus"));
            const CarnetEntry *w = c->last(QStringLiteral("pneus_neige"));
            const CarnetEntry *s = c->last(QStringLiteral("pneus_ete"));
            const CarnetEntry *cur = c->winterTyres() ? w : s;
            big = cur ? (c->winterTyres() ? QStringLiteral("Neige") : QStringLiteral("Été")) : QStringLiteral("—");
            int season = 0;
            const int total = cur ? c->tyreKm(c->winterTyres(), &season) : 0;
            small = !cur ? QStringLiteral("Aucun changement noté")
                  : total > season ? QStringLiteral("%1 km, dont %2 cette saison").arg(km(total), km(season))
                                   : QStringLiteral("%1 km depuis le montage").arg(km(season));
        } else {
            caption(p, in, QStringLiteral("Dernière vidange"));
            const CarnetEntry *v = c->last(QStringLiteral("vidange"));
            big = v ? QStringLiteral("il y a %1 km").arg(km(qMax(0, odo - v->km))) : QStringLiteral("—");
            small = v ? QStringLiteral("%1 · %2 km").arg(Ui::frenchDay(v->date), km(v->km)) : QStringLiteral("À renseigner");
        }
        p.setPen(kText);
        p.setFont(Theme::font(40, Theme::Light));
        p.drawText(QRect(in.x(), in.y() + 36, in.width(), 56), Qt::AlignLeft | Qt::AlignVCenter, big);
        p.setPen(kText2);
        p.setFont(Theme::font(19));
        p.drawText(QRect(in.x(), in.y() + 96, in.width(), 40), Qt::AlignLeft | Qt::AlignVCenter,
                   p.fontMetrics().elidedText(small, Qt::ElideRight, in.width()));
        p.restore();
    }

    const QRect tl = timelineRect();
    // ---- timeline
    const qreal e = easeOut((t - 150) / 600.0);
    p.save();
    p.setOpacity(e);
    p.translate(0, 20 * (1 - e));
    p.drawPixmap(tl.topLeft(), m_timeline);
    caption(p, tl.adjusted(36, 34, 0, 0), QStringLiteral("Historique"));
    // add button
    const QRect add = addRect();
    p.setPen(Qt::NoPen);
    p.setBrush(kAccent);
    p.drawRoundedRect(add, 28, 28);
    p.setPen(QPen(Qt::white, 2.4, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(add.x() + 30, add.center().y()), QPointF(add.x() + 46, add.center().y()));
    p.drawLine(QPointF(add.x() + 38, add.center().y() - 8), QPointF(add.x() + 38, add.center().y() + 8));
    p.setFont(Theme::font(22, Theme::Medium));
    p.drawText(add.adjusted(58, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, QStringLiteral("Ajouter"));
    p.restore();
}

void CarnetPanel::paintRows(QPainter &p, int x, int y, int w, int top, int bottom) {
    const QList<CarnetEntry> all = Carnet::instance()->entries();
    for (int i = all.size() - 1; i >= 0; --i) {
        const CarnetEntry &en = all[i];
        const bool milestone = en.type == QLatin1String("km");
        const int h = milestone ? 52 : 78;
        if (y + h >= top && y <= bottom) {
            const QRect row(x, y, w, h);
            // date | km | label
            p.setPen(kText2);
            p.setFont(Theme::font(milestone ? 20 : 22));
            p.drawText(QRect(row.x() + 12, row.y(), 210, h), Qt::AlignVCenter | Qt::AlignLeft, Ui::frenchDay(en.date));
            p.setPen(milestone ? kText2 : kText);
            p.setFont(Theme::font(milestone ? 20 : 24, milestone ? Theme::Regular : Theme::Medium));
            p.drawText(QRect(row.x() + 220, row.y(), 170, h), Qt::AlignVCenter | Qt::AlignRight,
                       QStringLiteral("%1 km").arg(km(en.km)));
            // timeline dot + vertical rule
            const QPointF dot(row.x() + 430, row.center().y());
            p.setPen(QPen(QColor(255, 255, 255, 40), 2));
            p.drawLine(QPointF(dot.x(), row.top()), QPointF(dot.x(), row.bottom()));
            p.setPen(Qt::NoPen);
            p.setBrush(milestone ? QColor(255, 255, 255, 90) : typeColor(en.type));
            p.drawEllipse(dot, milestone ? 5 : 9, milestone ? 5 : 9);
            if (!milestone) {
                p.setPen(kText);
                p.setFont(Theme::font(26));
                QString label = Carnet::label(en.type);
                p.drawText(QRect(row.x() + 466, row.y() + 8, 420, 36), Qt::AlignVCenter | Qt::AlignLeft, label);
                if (!en.note.isEmpty()) {
                    p.setPen(kText2);
                    p.setFont(Theme::font(19));
                    p.drawText(QRect(row.x() + 466, row.y() + 42, row.width() - 500, 28), Qt::AlignVCenter | Qt::AlignLeft,
                               p.fontMetrics().elidedText(en.note, Qt::ElideRight, row.width() - 500));
                }
            }
        }
        y += h;
    }
}

void CarnetPanel::mousePressEvent(QMouseEvent *ev) {
    m_pressY = ev->pos().y();
    m_pressScroll = m_scroll;
    m_dragged = false;
}

void CarnetPanel::mouseMoveEvent(QMouseEvent *ev) {
    if (m_pressY < 0 || !timelineRect().contains(ev->pos())) return;
    const int dy = ev->pos().y() - m_pressY;
    if (qAbs(dy) > 12) m_dragged = true;
    if (!m_dragged) return;
    const int maxScroll = qMax(0, contentHeight() - (timelineRect().height() - 108));
    m_scroll = qBound<qreal>(0, m_pressScroll - dy, maxScroll);
    update(timelineRect());
}

void CarnetPanel::mouseReleaseEvent(QMouseEvent *ev) {
    if (!m_dragged && addRect().contains(ev->pos())) {
        m_add->setGeometry(parentWidget()->rect());
        m_add->open();
    }
    m_pressY = -1;
}

// ============================================================ AddEntryView
// Types offered in the dialog (in Carnet::types() order, without the automatic milestone).
static QList<int> dialogTypes() {
    QList<int> out;
    for (int i = 0; i < Carnet::types().size(); ++i)
        if (qstrcmp(Carnet::types()[i].id, "km") != 0) out << i;
    out << [] { for (int i = 0; i < Carnet::types().size(); ++i) if (!qstrcmp(Carnet::types()[i].id, "km")) return i; return 0; }();
    return out;   // "Kilométrage" last
}

AddEntryView::AddEntryView(QWidget *parent, const QImage &frost) : QWidget(parent), m_frost(frost) {
    if (!frost.isNull()) m_glass = Theme::glassPanel(frost, panel(), 40, 0.10);
}

QRect AddEntryView::panel() const { return QRect(260, 60, 1400, 600); }

QRect AddEntryView::typeRect(int i) const {
    const QRect p = panel();
    return QRect(p.x() + 40 + (i % 2) * 300, p.y() + 110 + (i / 2) * 76, 284, 64);
}

QRect AddEntryView::keyRect(int i) const {
    // 0..11 : 1 2 3 / 4 5 6 / 7 8 9 / ⌫ 0 ↺
    const QRect p = panel();
    return QRect(p.x() + 760 + (i % 3) * 196, p.y() + 210 + (i / 3) * 76, 180, 64);
}

void AddEntryView::open() {
    m_type = 0;
    m_km = Carnet::instance()->currentKm();
    m_typed = false;
    m_date = Carnet::today();
    show();
    raise();
}

void AddEntryView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.fillRect(rect(), QColor(0, 0, 0, 150));
    const QRect pr = panel();
    if (!m_glass.isNull()) p.drawPixmap(pr.topLeft(), m_glass);
    else Theme::plainPanel(p, pr, 40);   // baked backgrounds: no frost to cut the glass from

    p.setPen(kText);
    p.setFont(Theme::font(34, Theme::Medium));
    p.drawText(QRect(pr.x() + 40, pr.y() + 28, 700, 56), Qt::AlignVCenter, QStringLiteral("Nouvelle entrée"));

    const QList<int> types = dialogTypes();
    for (int i = 0; i < types.size(); ++i) {
        const QRect r = typeRect(i);
        const bool sel = types[i] == m_type;
        p.setPen(Qt::NoPen);
        p.setBrush(sel ? QColor(61, 139, 255, 210) : QColor(255, 255, 255, m_pressed == r ? 50 : 22));
        p.drawRoundedRect(r, 20, 20);
        p.setPen(sel ? Qt::white : kText);
        p.setFont(Theme::font(23, sel ? Theme::Medium : Theme::Regular));
        p.drawText(r, Qt::AlignCenter, QString::fromUtf8(Carnet::types()[types[i]].label));
    }

    // date row
    const QRect date(pr.x() + 760, pr.y() + 40, 580, 56);
    p.setPen(kText2);
    p.setFont(Theme::font(22));
    p.drawText(date.adjusted(0, -40, 0, -40), Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("Date"));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 22));
    p.drawRoundedRect(date, 18, 18);
    // « ‹ date › » : outer chevrons = one month, inner = one day
    for (int side = 0; side < 2; ++side) {
        p.save();
        if (side) { p.translate(date.right(), date.center().y()); p.rotate(180); }
        else p.translate(date.x(), date.center().y());
        Icons::draw(p, Icons::ChevronLeft, QRectF(14, -14, 28, 28), kText);
        Icons::draw(p, Icons::ChevronLeft, QRectF(28, -14, 28, 28), kText);
        Icons::draw(p, Icons::ChevronLeft, QRectF(84, -14, 28, 28), kText);
        p.restore();
    }
    p.setPen(kText);
    p.setFont(Theme::font(26));
    p.drawText(date, Qt::AlignCenter, Ui::frenchDay(m_date));

    // km display + keypad
    const QRect kmr(pr.x() + 760, pr.y() + 116, 572, 76);
    p.setPen(kText2);
    p.setFont(Theme::font(22));
    p.drawText(QRect(kmr.x(), kmr.y(), 120, kmr.height()), Qt::AlignVCenter, QStringLiteral("Km"));
    p.setPen(kText);
    p.setFont(Theme::font(48, Theme::Light));
    p.drawText(kmr.adjusted(0, 0, -8, 0), Qt::AlignVCenter | Qt::AlignRight, km(m_km));
    const char *keys[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "⌫", "0", "Actuel"};
    for (int i = 0; i < 12; ++i) {
        const QRect r = keyRect(i);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(255, 255, 255, m_pressed == r ? 60 : 26));
        p.drawRoundedRect(r, 18, 18);
        p.setPen(kText);
        p.setFont(Theme::font(i == 11 ? 22 : 30));
        p.drawText(r, Qt::AlignCenter, QString::fromUtf8(keys[i]));
    }

    // actions
    const QRect cancel(pr.x() + 40, pr.bottom() - 96, 284, 64), save(pr.x() + 340, pr.bottom() - 96, 284, 64);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 22));
    p.drawRoundedRect(cancel, 32, 32);
    p.setBrush(kAccent);
    p.drawRoundedRect(save, 32, 32);
    p.setPen(kText);
    p.setFont(Theme::font(24, Theme::Medium));
    p.drawText(cancel, Qt::AlignCenter, QStringLiteral("Annuler"));
    p.setPen(Qt::white);
    p.drawText(save, Qt::AlignCenter, QStringLiteral("Enregistrer"));
}

void AddEntryView::mousePressEvent(QMouseEvent *ev) {
    m_pressed = QRect();
    for (int i = 0; i < 12; ++i) if (keyRect(i).contains(ev->pos())) m_pressed = keyRect(i);
    for (int i = 0; i < dialogTypes().size(); ++i) if (typeRect(i).contains(ev->pos())) m_pressed = typeRect(i);
    update();
}

void AddEntryView::mouseReleaseEvent(QMouseEvent *ev) {
    const QPoint pt = ev->pos();
    m_pressed = QRect();
    const QRect pr = panel();
    const QList<int> types = dialogTypes();
    for (int i = 0; i < types.size(); ++i)
        if (typeRect(i).contains(pt)) m_type = types[i];
    for (int i = 0; i < 12; ++i) {
        if (!keyRect(i).contains(pt)) continue;
        if (i == 9) m_km /= 10;                                         // backspace
        else if (i == 11) { m_km = Carnet::instance()->currentKm(); m_typed = false; }
        else {
            const int digit = i == 10 ? 0 : i + 1;
            if (!m_typed) { m_km = 0; m_typed = true; }
            if (m_km < 100000000 / 10) m_km = m_km * 10 + digit;
        }
    }
    const QRect date(pr.x() + 760, pr.y() + 40, 580, 56);
    if (date.contains(pt)) {
        const int dx = pt.x() - date.x(), sign = pt.x() < date.center().x() ? -1 : 1;
        const bool month = dx < 70 || dx > date.width() - 70;
        m_date = month ? m_date.addMonths(sign) : m_date.addDays(sign);
    }
    if (QDate::currentDate().year() >= 2020 && m_date > QDate::currentDate()) m_date = QDate::currentDate();
    if (QRect(pr.x() + 40, pr.bottom() - 96, 284, 64).contains(pt) || !pr.contains(pt)) hide();
    if (QRect(pr.x() + 340, pr.bottom() - 96, 284, 64).contains(pt) && m_km > 0) {
        CarnetEntry e;
        e.date = m_date;
        e.km = m_km;
        e.type = QString::fromLatin1(Carnet::types()[m_type].id);
        Carnet::instance()->add(e);
        hide();
    }
    update();
}

// ========================================================= ServiceEditView
static const int kKmChips[] = {10000, 15000, 20000, 25000, 30000, 0};
static const int kMonthChips[] = {6, 12, 24, 0};

ServiceEditView::ServiceEditView(QWidget *parent, const QImage &frost) : QWidget(parent) {
    if (!frost.isNull()) m_glass = Theme::glassPanel(frost, panel(), 40, 0.10);
    hide();
}

QRect ServiceEditView::minus(int row) const { return QRect(panel().x() + 300, panel().y() + 150 + row * 170, 72, 72); }
QRect ServiceEditView::plus(int row) const { return QRect(panel().x() + 700, panel().y() + 150 + row * 170, 72, 72); }
QRect ServiceEditView::chip(int row, int i) const {
    return QRect(panel().x() + 300 + i * 150, panel().y() + 236 + row * 170, 138, 52);
}

void ServiceEditView::open(const QString &type, const QString &label) {
    m_type = type;
    m_label = label;
    const CarnetType *t = Carnet::type(type);
    m_km = Config::intervalKm(type, t ? t->intervalKm : 0);
    m_months = Config::intervalMonths(type, t ? t->intervalMonths : 0);
    show();
    raise();
    update();
}

void ServiceEditView::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    p.fillRect(rect(), QColor(0, 0, 0, 150));
    const QRect pr = panel();
    if (!m_glass.isNull()) p.drawPixmap(pr.topLeft(), m_glass);
    else Theme::plainPanel(p, pr, 40);   // baked backgrounds: no frost to cut the glass from
    p.setPen(kText);
    p.setFont(Theme::font(34, Theme::Medium));
    p.drawText(QRect(pr.x() + 48, pr.y() + 30, 900, 56), Qt::AlignVCenter, m_label);
    p.setPen(kText2);
    p.setFont(Theme::font(21));
    p.drawText(QRect(pr.x() + 48, pr.y() + 82, 1100, 36), Qt::AlignVCenter,
               QStringLiteral("Rappel à la première des deux limites atteinte, après la dernière intervention du carnet."));

    for (int row = 0; row < 2; ++row) {
        const int value = row == 0 ? m_km : m_months;
        p.setPen(kText2);
        p.setFont(Theme::font(26));
        p.drawText(QRect(pr.x() + 48, minus(row).y(), 240, 72), Qt::AlignVCenter,
                   row == 0 ? QStringLiteral("Tous les") : QStringLiteral("ou tous les"));
        for (const QRect &b : {minus(row), plus(row)}) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(255, 255, 255, 30));
            p.drawEllipse(b);
            p.setPen(QPen(kText, 2.6, Qt::SolidLine, Qt::RoundCap));
            p.drawLine(QPointF(b.center().x() - 12, b.center().y()), QPointF(b.center().x() + 12, b.center().y()));
            if (b == plus(row)) p.drawLine(QPointF(b.center().x(), b.center().y() - 12), QPointF(b.center().x(), b.center().y() + 12));
        }
        p.setPen(kText);
        p.setFont(Theme::font(40, Theme::Light));
        const QString txt = value <= 0 ? QStringLiteral("—")
                          : row == 0 ? QStringLiteral("%1 km").arg(km(value))
                                     : value % 12 == 0 ? QStringLiteral("%1 an%2").arg(value / 12).arg(value >= 24 ? QStringLiteral("s") : QString())
                                                       : QStringLiteral("%1 mois").arg(value);
        p.drawText(QRect(minus(row).right(), minus(row).y(), plus(row).left() - minus(row).right(), 72), Qt::AlignCenter, txt);
        const int n = row == 0 ? 6 : 4;
        for (int i = 0; i < n; ++i) {
            const int v = row == 0 ? kKmChips[i] : kMonthChips[i];
            const QRect r = chip(row, i);
            const bool sel = v == value || (v == 0 && value <= 0);
            p.setPen(Qt::NoPen);
            p.setBrush(sel ? QColor(61, 139, 255, 200) : QColor(255, 255, 255, 22));
            p.drawRoundedRect(r, 26, 26);
            p.setPen(sel ? Qt::white : kText);
            p.setFont(Theme::font(20));
            p.drawText(r, Qt::AlignCenter, v == 0 ? QStringLiteral("Aucun")
                                           : row == 0 ? QStringLiteral("%1k").arg(v / 1000)
                                                      : v % 12 == 0 ? QStringLiteral("%1 an%2").arg(v / 12).arg(v >= 24 ? QStringLiteral("s") : QString())
                                                                    : QStringLiteral("%1 mois").arg(v));
        }
    }
    const QRect cancel(pr.right() - 640, pr.bottom() - 100, 284, 64), save(pr.right() - 332, pr.bottom() - 100, 284, 64);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 22));
    p.drawRoundedRect(cancel, 32, 32);
    p.setBrush(kAccent);
    p.drawRoundedRect(save, 32, 32);
    p.setPen(kText);
    p.setFont(Theme::font(24, Theme::Medium));
    p.drawText(cancel, Qt::AlignCenter, QStringLiteral("Annuler"));
    p.setPen(Qt::white);
    p.drawText(save, Qt::AlignCenter, QStringLiteral("Enregistrer"));
}

void ServiceEditView::mouseReleaseEvent(QMouseEvent *ev) {
    const QPoint pt = ev->pos();
    const QRect pr = panel();
    if (minus(0).contains(pt)) m_km = qMax(0, m_km - 1000);
    if (plus(0).contains(pt)) m_km = qMin(60000, m_km + 1000);
    if (minus(1).contains(pt)) m_months = qMax(0, m_months - 1);
    if (plus(1).contains(pt)) m_months = qMin(48, m_months + 1);
    for (int i = 0; i < 6; ++i) if (chip(0, i).contains(pt)) m_km = kKmChips[i];
    for (int i = 0; i < 4; ++i) if (chip(1, i).contains(pt)) m_months = kMonthChips[i];
    if (QRect(pr.right() - 640, pr.bottom() - 100, 284, 64).contains(pt) || !pr.contains(pt)) hide();
    if (QRect(pr.right() - 332, pr.bottom() - 100, 284, 64).contains(pt)) {
        Config::setIntervalKm(m_type, m_km);
        Config::setIntervalMonths(m_type, m_months);
        emit saved();
        hide();
    }
    update();
}

#include "carnetview.moc"
