// Small shared UI helpers (easing, French dates, km formatting) and the service schedule.
#pragma once
#include <QDate>
#include <QDateTime>
#include <QList>
#include <QString>

namespace Ui {
inline qreal easeOut(qreal x) {           // close to cubic-bezier(.2,.8,.2,1)
    x = x < 0 ? 0 : x > 1 ? 1 : x;
    const qreal i = 1 - x;
    return 1 - i * i * i;
}
QString month(int m);                     // "janv." ...
QString frenchDate(const QDateTime &d);   // "lun. 30 nov."
QString frenchMonthYear(const QDate &d);  // "juin 2027"
QString frenchDay(const QDate &d);        // "19 oct. 2026"
QString km(int v);                        // 8400 -> "8 400"
}

struct ServiceStatus {
    QString id, label, due, reminder;   // id empty for informative rows (tyres)
    qreal fraction = 1;   // remaining part of the interval
    bool soon = false, overdue = false, unknown = false;
};
QList<ServiceStatus> serviceStatus();
