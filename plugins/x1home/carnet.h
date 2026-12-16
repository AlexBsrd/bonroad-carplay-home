// Car logbook ("carnet"): kilometre milestones and maintenance events, stored as
// CSV on NVM (date;km;type;note). Service due dates are derived from it.
#pragma once
#include <QDate>
#include <QList>
#include <QObject>
#include <QString>

struct CarnetEntry {
    QDate date;        // may be invalid (unknown)
    int km = -1;
    QString type;      // see Carnet::types()
    QString note;
};

struct CarnetType {
    const char *id;
    const char *label;     // UTF-8
    int intervalKm;        // 0 = none
    int intervalMonths;    // 0 = none
    bool service;          // listed in the service schedule
};

class Carnet : public QObject {
    Q_OBJECT
public:
    static Carnet *instance();
    static const QList<CarnetType> &types();
    static const CarnetType *type(const QString &id);
    static QString label(const QString &id);
    // today if the head unit clock is set, else the newest logbook date (clock stays at 1970
    // until something sets it)
    static QDate today();

    QList<CarnetEntry> entries() const { return m_entries; }     // sorted by km, then date
    int currentKm() const;                                      // CAN odometer if known, else last entry
    const CarnetEntry *last(const QString &type) const;
    double kmPerDay() const;                                    // recent pace from milestones (0 if unknown)
    bool winterTyres() const;                                   // last tyre change was "neige"
    // km driven on winter (or summer) tyres: every season they were mounted, from the logbook
    // (assumes one set of each); *season = km since they were last mounted (0 if not mounted)
    int tyreKm(bool winter, int *season = nullptr) const;

    void add(const CarnetEntry &e);

signals:
    void changed();
    void milestone(int km);   // automatic thousand-km entry just added (notification)

private slots:
    void onOdometer();

private:
    explicit Carnet(QObject *parent = nullptr);
    void load();
    void save() const;
    QString path() const;
    QList<CarnetEntry> m_entries;
};
