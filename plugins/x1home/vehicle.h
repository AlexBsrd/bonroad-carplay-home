// Vehicle state for the carscreen UI: wraps the firmware's Setting singleton
// (lights, reverse, radars, ignition) and keeps optional metrics that are only
// shown once the CAN box actually provides them.
#pragma once
#include <QObject>
#include <QElapsedTimer>
#include <QDateTime>
#include <QHash>
#include <QString>
#include <QStringList>

class QTimer;
class QFile;

// MCU protocol message as emitted by Setting::onHcProtocol (libappmcucommunication v2).
// Layout from disassembly (ctor/copy/dtor): 16 bytes, payload shared by refcount at +14.
// Only ever read here (never copied or destroyed by our code).
struct HcProtocolWrapper {
    int type;            // 2 key, 3 car (HcCar), 4 radio, 5 control, 6 bluetooth
    int sub;
    void *payload;
    unsigned short u12;
    unsigned char ref, pad;
};
struct HcCarRaw {        // HcCar, 20 bytes: data deep-copied by the wrapper
    int cmd;
    int sub;
    unsigned short len;
    unsigned short pad;
    const unsigned char *data;
    int extra;
};

class Vehicle : public QObject {
    Q_OBJECT
public:
    static Vehicle *instance();
    static void startCarChannel();   // what the stock home does: opens the CAN box UART
    static void scheduleCarChannel(); // startCarChannel() carChannelDelayMs later (call after the first frame)
    static int carChannelDelayMs;     // 15 s for a key test (stock UI just killed), 1 s when started at boot

    bool lightsOn() const { return m_lights; }
    bool reverse() const { return m_reverse; }
    bool accOn() const { return m_acc; }
    QList<int> frontRadar() const { return m_front; }   // 4 sensors, left to right on screen, 0 = nothing, 1 = closest .. 6
    QList<int> rearRadar() const { return m_rear; }
    bool clockFromCar() const { return m_clockSet; }
    qint64 tripSeconds() const { return m_trip.elapsed() / 1000; }   // since the home started (or contact on)

    // Optional metrics (keys: oil_c, outside_c, range_km, fuel_l, avg_l100, avg_kmh, odometer_km).
    bool has(const QString &key) const { return m_metrics.contains(key); }
    double metric(const QString &key) const { return m_metrics.value(key); }
    void setMetric(const QString &key, double v);

    // Check Control style alerts decoded from the bus (empty until decoded).
    QStringList alerts() const { return m_alerts; }

signals:
    void lightsChanged(bool on);
    void reverseChanged(bool on);
    void accChanged(bool on);
    void engineChanged(bool running);   // 0x35 rpm: > 300 running, 0 stopped; the first value is not signalled
    void radarChanged(const QList<int> &front, const QList<int> &rear);
    void metricsChanged();
    void alertsChanged();

public slots:
    void onCanFrame(int cmd, const QByteArray &data);   // decoded CAN box frame (CanBox::frame)

private slots:
    void flushBoxLog();   // NVM copy of the frame log (box.log), every 2 s
    void onHc(const HcProtocolWrapper &w);   // diagnostic: log MCU car messages (stderr)
    void onRefreshTime();
    void onLights(bool on);
    void onFirmwareLights(bool on);
    void onReverse(bool on);
    void onFrontRadar(int a, int b, int c, int d);
    void onRearRadar(int a, int b, int c, int d);
    void onRaw(unsigned char *data, int len);
    void onRawU(uchar *data, int len);
    void pollAcc();

private:
    explicit Vehicle(QObject *parent = nullptr);
    void connectFirmware();

    QObject *m_setting = nullptr;
    QTimer *m_poll = nullptr;
    bool m_lights = false, m_reverse = false, m_acc = true;
    int m_engine = -1;   // unknown until the first 0x35
    QElapsedTimer m_trip;
    int m_tripOdo = 0;
    QList<int> m_front, m_rear;
    QHash<QString, double> m_metrics;
    QStringList m_alerts;
    QFile *m_canLog = nullptr;
    bool m_clockSet = false;
    void onBoxLights(bool on);   // 0x24: applied and saved as the start-up state
    static QString lightsFile();
    bool m_boxLights = false;   // lights known from the CAN box (0x24): firmware signal ignored
    QHash<int, QByteArray> m_lastFrame;   // per command, for change-only logging
};
