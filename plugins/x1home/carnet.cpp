#include "carnet.h"
#include "config.h"
#include "vehicle.h"
#include "carnet_seed.h"

#include <QFile>
#include <QSettings>
#include <QStringList>
#include <QTextStream>
#include <algorithm>

const QList<CarnetType> &Carnet::types() {
    // intervals can be overridden in carscreen.ini, section [intervalles] (<id>_km, <id>_mois)
    static QList<CarnetType> t = QList<CarnetType>()
        << CarnetType{"vidange", "Vidange + filtre", 30000, 24, true}   // option 8KA (usine) : 30 000 km / 24 mois
        << CarnetType{"plaquettes_av", "Plaquettes avant", 40000, 0, true}
        << CarnetType{"plaquettes_ar", "Plaquettes arrière", 50000, 0, true}
        << CarnetType{"liquide_frein", "Liquide de frein", 0, 24, true}
        << CarnetType{"controle_technique", "Contrôle technique", 0, 24, true}
        << CarnetType{"pneus_neige", "Pneus neige", 0, 0, false}
        << CarnetType{"pneus_ete", "Pneus été", 0, 0, false}
        << CarnetType{"pare_brise", "Pare-brise", 0, 0, false}
        << CarnetType{"km", "Kilométrage", 0, 0, false}
        << CarnetType{"autre", "Autre", 0, 0, false};
    return t;
}

const CarnetType *Carnet::type(const QString &id) {
    for (const CarnetType &t : types())
        if (id == QLatin1String(t.id)) return &t;
    return nullptr;
}

QString Carnet::label(const QString &id) {
    const CarnetType *t = type(id);
    return t ? QString::fromUtf8(t->label) : id;
}

QDate Carnet::today() {
    const QDate d = QDate::currentDate();
    if (d.year() >= 2020) return d;
    QDate newest;
    for (const CarnetEntry &e : instance()->m_entries)
        if (e.date.isValid() && (!newest.isValid() || e.date > newest)) newest = e.date;
    return newest.isValid() ? newest : QDate(2026, 1, 1);
}

Carnet *Carnet::instance() {
    static Carnet *c = new Carnet();
    return c;
}

Carnet::Carnet(QObject *parent) : QObject(parent) {
    load();
    connect(Vehicle::instance(), SIGNAL(metricsChanged()), this, SLOT(onOdometer()));
}

QString Carnet::path() const { return Config::dir() + QStringLiteral("/carnet.csv"); }

static bool lessEntry(const CarnetEntry &a, const CarnetEntry &b) {
    if (a.km != b.km) return a.km < b.km;
    return a.date < b.date;
}

void Carnet::load() {
    QByteArray data;
    QFile f(path());
    if (f.open(QIODevice::ReadOnly)) {
        data = f.readAll();
    } else {
        // first run: the logbook embedded at build time (assets/carnet/carnet_initial.csv)
        data = QByteArray(reinterpret_cast<const char *>(carnet_seed), int(carnet_seed_len));
        QFile out(path());
        if (out.open(QIODevice::WriteOnly)) out.write(data);
    }
    m_entries.clear();
    for (const QString &line : QString::fromUtf8(data).split(QLatin1Char('\n'))) {
        if (line.trimmed().isEmpty() || line.startsWith(QLatin1Char('#'))) continue;
        const QStringList p = line.split(QLatin1Char(';'));
        if (p.size() < 3) continue;
        CarnetEntry e;
        e.date = QDate::fromString(p[0].trimmed(), QStringLiteral("yyyy-MM-dd"));
        e.km = p[1].trimmed().toInt();
        e.type = p[2].trimmed();
        e.note = p.size() > 3 ? QStringList(p.mid(3)).join(QStringLiteral(";")).trimmed() : QString();
        m_entries << e;
    }
    std::stable_sort(m_entries.begin(), m_entries.end(), lessEntry);
}

void Carnet::save() const {
    QFile f(path());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return;
    QTextStream t(&f);
    t.setCodec("UTF-8");
    t << QString::fromUtf8("# carnet du X1 : date;km;type;note\n");
    for (const CarnetEntry &e : m_entries)
        t << (e.date.isValid() ? e.date.toString(QStringLiteral("yyyy-MM-dd")) : QString()) << ';' << e.km << ';'
          << e.type << ';' << e.note << '\n';
}

void Carnet::add(const CarnetEntry &e) {
    m_entries << e;
    std::stable_sort(m_entries.begin(), m_entries.end(), lessEntry);
    save();
    emit changed();
}

int Carnet::currentKm() const {
    Vehicle *v = Vehicle::instance();
    if (v->has(QStringLiteral("odometer_km"))) return int(v->metric(QStringLiteral("odometer_km")));
    int km = Config::odometerKm();
    for (const CarnetEntry &e : m_entries) km = qMax(km, e.km);
    return km;
}

const CarnetEntry *Carnet::last(const QString &type) const {
    for (int i = m_entries.size() - 1; i >= 0; --i)
        if (m_entries[i].type == type) return &m_entries[i];
    return nullptr;
}

double Carnet::kmPerDay() const {
    // pace over the last ~6 months of dated entries
    const CarnetEntry *newest = nullptr, *oldest = nullptr;
    const QDate limit = today().addMonths(-6);
    for (const CarnetEntry &e : m_entries) {
        if (!e.date.isValid() || e.km <= 0) continue;
        if (!newest || e.date > newest->date) newest = &e;
        if (e.date >= limit && (!oldest || e.date < oldest->date)) oldest = &e;
    }
    if (!newest || !oldest || newest == oldest) return 0;
    const int days = oldest->date.daysTo(newest->date);
    return days > 0 ? double(newest->km - oldest->km) / days : 0;
}

bool Carnet::winterTyres() const {
    for (int i = m_entries.size() - 1; i >= 0; --i) {
        if (m_entries[i].type == QLatin1String("pneus_neige")) return true;
        if (m_entries[i].type == QLatin1String("pneus_ete")) return false;
    }
    return false;
}

int Carnet::tyreKm(bool winter, int *season) const {
    const QString on = winter ? QStringLiteral("pneus_neige") : QStringLiteral("pneus_ete");
    const QString off = winter ? QStringLiteral("pneus_ete") : QStringLiteral("pneus_neige");
    int total = 0, mountedAt = -1;
    for (const CarnetEntry &e : m_entries) {      // sorted by km
        if (e.type == on && mountedAt < 0) mountedAt = e.km;
        else if (e.type == off && mountedAt >= 0) { total += e.km - mountedAt; mountedAt = -1; }
    }
    const int now = mountedAt >= 0 ? qMax(0, currentKm() - mountedAt) : 0;
    if (season) *season = now;
    return total + now;
}

void Carnet::onOdometer() {
    // automatic milestone each time the odometer read on the CAN bus passes a new thousand
    Vehicle *v = Vehicle::instance();
    if (!v->has(QStringLiteral("odometer_km"))) return;
    if (QDate::currentDate().year() < 2020) return;   // wait for the car clock (CAN box 0x36): right date
    const int km = int(v->metric(QStringLiteral("odometer_km")));
    int lastMilestone = 0;
    for (const CarnetEntry &e : m_entries)
        if (e.type == QLatin1String("km")) lastMilestone = qMax(lastMilestone, e.km);
    if (km / 1000 > lastMilestone / 1000 && km - lastMilestone < 5000) {   // sanity: ignore wild jumps
        CarnetEntry e;
        e.date = today();
        e.km = km / 1000 * 1000;
        e.type = QStringLiteral("km");
        add(e);
        emit milestone(e.km);
    }
}
#include "carnet.moc"
