#include "ui.h"
#include <QChar>

namespace Ui {
static const char *kMonths[] = {"janv.", "févr.", "mars", "avr.", "mai", "juin",
                                "juil.", "août", "sept.", "oct.", "nov.", "déc."};

QString month(int m) { return QString::fromUtf8(kMonths[qBound(1, m, 12) - 1]); }

QString frenchDate(const QDateTime &d) {
    static const char *days[] = {"lun.", "mar.", "mer.", "jeu.", "ven.", "sam.", "dim."};
    return QStringLiteral("%1 %2 %3").arg(QString::fromUtf8(days[d.date().dayOfWeek() - 1]))
        .arg(d.date().day()).arg(month(d.date().month()));
}

QString frenchMonthYear(const QDate &d) { return QStringLiteral("%1 %2").arg(month(d.month())).arg(d.year()); }

QString frenchDay(const QDate &d) {
    return d.isValid() ? QStringLiteral("%1 %2 %3").arg(d.day()).arg(month(d.month())).arg(d.year()) : QStringLiteral("—");
}

QString km(int v) {
    QString s = QString::number(qAbs(v));
    for (int i = s.size() - 3; i > 0; i -= 3) s.insert(i, QChar(0x202F));
    return v < 0 ? QStringLiteral("-") + s : s;
}
}
