#include "config.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QTextStream>

namespace {
QString iniPath() { return Config::dir() + QStringLiteral("/carscreen.ini"); }

QSettings &ini() {
    static QSettings s(iniPath(), QSettings::IniFormat);
    s.setIniCodec("UTF-8");
    return s;
}

}

namespace Config {

QString dir() {
    static QString d;
    if (d.isEmpty()) d = QString::fromLocal8Bit(qgetenv("CARSCREEN_DIR"));   // PC preview (tools/run-arm-preview.sh)
    if (d.isEmpty()) {
        const QString nvm = QStringLiteral("/media/flash/nvm");
        d = QFileInfo(nvm).isWritable() ? nvm + QStringLiteral("/carscreen") : QStringLiteral("/tmp/carscreen");
        QDir().mkpath(d);
    }
    return d;
}

void ensureDefaults() {
    if (QFileInfo(iniPath()).exists()) return;
    QFile f(iniPath());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream t(&f);
    t.setCodec("UTF-8");
    t << QString::fromUtf8("; carscreen : réglages de l'accueil X1 (modifiable par telnet)\n"
         "[general]\n"
         "; prenom affiche dans les salutations (vide : aucun)\n"
         "driver=\n"
         "model=X1\n"
         "reminder_days=30\n"
         "reminder_km=1000\n"
         "\n"
         "; Intervalles d'entretien (le carnet carnet.csv donne la dernière intervention).\n"
         "[intervalles]\n"
         "vidange_km=30000\nvidange_mois=24\n"
         "plaquettes_av_km=40000\nplaquettes_ar_km=50000\n"
         "liquide_frein_mois=24\ncontrole_technique_mois=24\n"
         "\n"
         "; Échéances fixes (AAAA-MM-JJ), prioritaires sur le calcul. CT : carte grise, X.1 \"visite avant le\".\n"
         "[echeances]\n"
         "; controle_technique=2030-01-31\n");
}

QString driver() { return ini().value(QStringLiteral("general/driver")).toString().trimmed(); }
int odometerKm() { return ini().value(QStringLiteral("general/odometer_km"), -1).toInt(); }
int reminderDays() { return ini().value(QStringLiteral("general/reminder_days"), 30).toInt(); }
int reminderKm() { return ini().value(QStringLiteral("general/reminder_km"), 1000).toInt(); }

QString model() { return ini().value(QStringLiteral("general/model"), QStringLiteral("X1")).toString(); }

QDate dueDate(const QString &type) {
    return QDate::fromString(ini().value(QStringLiteral("echeances/%1").arg(type)).toString(), QStringLiteral("yyyy-MM-dd"));
}

void setIntervalKm(const QString &type, int km) {
    ini().setValue(QStringLiteral("intervalles/%1_km").arg(type), km);
    ini().sync();
}

void setIntervalMonths(const QString &type, int months) {
    ini().setValue(QStringLiteral("intervalles/%1_mois").arg(type), months);
    ini().sync();
}

int intervalKm(const QString &type, int def) {
    return ini().value(QStringLiteral("intervalles/%1_km").arg(type), def).toInt();
}

int intervalMonths(const QString &type, int def) {
    return ini().value(QStringLiteral("intervalles/%1_mois").arg(type), def).toInt();
}

} // namespace Config
