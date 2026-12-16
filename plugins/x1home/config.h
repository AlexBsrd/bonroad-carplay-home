// User settings and maintenance schedule, stored in an ini file on the
// writable NVM partition so they survive reboots and firmware updates.
#pragma once
#include <QDate>
#include <QList>
#include <QString>

namespace Config {
QString dir();                        // /media/flash/nvm/carscreen (fallback /tmp/carscreen)
QString driver();                     // greeting name
int odometerKm();                     // optional manual value (CAN and logbook win)
int intervalKm(const QString &type, int def);    // [intervalles] <type>_km
int intervalMonths(const QString &type, int def); // [intervalles] <type>_mois
QString model();                      // "X1"
QDate dueDate(const QString &type);   // [echeances] fixed due date (e.g. CT from the registration card)
void setIntervalKm(const QString &type, int km);
void setIntervalMonths(const QString &type, int months);
int reminderDays();                   // remind when a date is closer than this
int reminderKm();                     // or a distance closer than this
void ensureDefaults();                // writes a commented template on first run
}
