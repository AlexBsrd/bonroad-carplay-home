#include "vehicle.h"
#include "config.h"
#include "canbox.h"
#include "debug.h"

#include <carscreen/fwapi.h>

#include <QDebug>
#include <QVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimer>
#include <QHash>
#include <QMutex>
#include <QElapsedTimer>
#include <cstdio>
#include <pthread.h>
#include <sys/time.h>
#include <time.h>

Vehicle *Vehicle::instance() {
    static Vehicle *v = new Vehicle();
    return v;
}

Vehicle::Vehicle(QObject *parent) : QObject(parent) {
    // monotonic: the head unit clock is still 1970 when the home starts (set from the car ~20 s later),
    // the goodbye screen showed a trip of decades (12/12)
    m_trip.start();
    for (int i = 0; i < 4; ++i) { m_front << 0; m_rear << 0; }
    // Last headlights state known from the box (NVM): the home starts in that ambiance, until the box
    // speaks again (~1 s after the first frame). Once it exists, the firmware's lights signal is ignored.
    QFile saved(lightsFile());
    if (saved.open(QIODevice::ReadOnly)) { m_lights = saved.readAll().startsWith('1'); m_boxLights = true; }
    connectFirmware();
    // CAN box frames come from the firmware's reader thread: queued to this (GUI) thread
    connect(CanBox::instance(), SIGNAL(frame(int,QByteArray)), this, SLOT(onCanFrame(int,QByteArray)));

    // Raw CAN logging, only when the flag file exists (to decode oil temp, CBS, Check Control).
    if (QFileInfo(Config::dir() + QStringLiteral("/canlog")).exists()) {
        QDir().mkpath(QStringLiteral("/tmp/carscreen"));
        m_canLog = new QFile(QStringLiteral("/tmp/carscreen/can.log"), this);
        if (!m_canLog->open(QIODevice::Append | QIODevice::Text)) { delete m_canLog; m_canLog = nullptr; }
    }

    // There is no ignition signal, only a getter: poll it.
    m_poll = new QTimer(this);
    m_poll->setInterval(250);
    connect(m_poll, SIGNAL(timeout()), this, SLOT(pollAcc()));
    m_poll->start();
    QTimer *flush = new QTimer(this);
    connect(flush, SIGNAL(timeout()), this, SLOT(flushBoxLog()));
    flush->start(2000);
}

// The stock home starts the car channel when the activity plugins are ready, i.e. once the
// system services (setup module...) are up. Ours replaces it, so do the same, late: v9 called it
// 2 s after start-up, before the first frame, and the UI never painted (blocked).
// ponytail: fixed delay after the first frame instead of the InfoModule "plugins ready" callback.
// Started at boot (permanent install) the serial port is free: open it early. Until the box reports
// the headlights, the firmware keeps the day backlight (duty 80, then 232 at night: v19 log); 20 s
// later it was the dark/bright/dark flicker seen at every start (11/12).
int Vehicle::carChannelDelayMs = 15000;

void Vehicle::scheduleCarChannel() {
    static bool once = false;
    if (once) return;
    once = true;
    QTimer *t = new QTimer(instance());
    t->setSingleShot(true);
    // Own thread: the CAN UART is opened blocking (rzc_can_serial_init: open(O_RDWR)). During a
    // key test the stock UI that held /dev/ttyS1 has just been killed, and its close may keep the
    // port locked: a blocked open must not freeze the UI (v9: blank screen).
    connect(t, &QTimer::timeout, []() {
        pthread_t th;
        if (pthread_create(&th, nullptr, [](void *) -> void * { startCarChannel(); return nullptr; }, nullptr) == 0)
            pthread_detach(th);
        else
            csTrace("car:thread failed");
    });
    t->start(carChannelDelayMs);
}

// Same sequence as the stock HomeView::activityPluginReadySlot (disassembled, v2.0.34).
// Each step is traced to the NVM (trace.log, recovered by the key script as trace_prev.log).
// A marker file is left during the sequence: if it is still there at the next start, the last
// attempt hung, and this one is skipped (no blank screen at every boot).
void Vehicle::startCarChannel() {
    const QString pending = Config::dir() + QStringLiteral("/carinit_pending");
    if (QFile::exists(pending)) {
        csTrace("car:skipped (previous attempt did not finish)");
        fprintf(stderr, "[carscreen] car channel skipped: previous attempt did not finish (delete %s to retry)\n",
                qPrintable(pending));
        return;
    }
    Setting *s = SettingProxy::getSettingInstance();
    if (!s) return;
    { QFile f(pending); if (f.open(QIODevice::WriteOnly)) { f.write("1\n"); f.flush(); f.close(); } }
    fprintf(stderr, "[carscreen] car channel: start\n");
    auto read = [](const QString &key, const QVariant &def) {
        return DataSaveControl::readSettingData(key, def, QString());
    };
    auto readStr = [&](const QString &key) {
        return read(key, QVariant(DataDefault::getDefault(key).toString())).toString();
    };
    CanBox::install();          // before the reader thread starts
    csTrace("car:hc");
    s->initializeHcProtocol();
    csTrace("car:display");
    s->setDisplaySourceSwitch(1);
    csTrace("car:settings");
    const QString idrive = readStr(SetupStrIdConst::BMWIDriverSettings);
    if (idrive == SetupStrIdConst::BMWIDriveA) s->setBMWIDrive(0);
    else if (idrive == SetupStrIdConst::BMWIDriveB) s->setBMWIDrive(1);
    const QString screen = readStr(SetupStrIdConst::OriginalCarsScreenSettings);
    const bool cic = screen == SetupStrIdConst::OriginalCarsBMW640X240 || screen == SetupStrIdConst::OriginalCarsBMW640X240_2
                  || screen == SetupStrIdConst::OriginalCarsBMW400X240 || screen == SetupStrIdConst::OriginalCarsBMW400X240_2;
    s->setBMWCCCCIC(cic ? 1 : 0);
    const QString camera = readStr(SetupStrIdConst::SetupCameraTypeSelection);
    const int delay = read(SetupStrIdConst::setupOemReverseExitDelayTime, QVariant(0)).toInt();
    s->setOemReverseExitDelayTime(camera == SetupStrIdConst::SetupCameraTypeOriginalCamera ? delay : 0);
    const QString bt = SetupStrIdConst::setupUseCarsBluetoothChannel;
    const bool block = read(bt, QVariant(DataDefault::getDefault(bt).toBool())).toBool();
    s->setBlockNextPrevKey(block);
    csTrace("car:done");
    QFile::remove(pending);
    fprintf(stderr, "[carscreen] car channel started: idrive=%s screen=%s cic=%d camera=%s delay=%d blockkeys=%d\n",
            qPrintable(idrive), qPrintable(screen), int(cic), qPrintable(camera), delay, int(block));
}

void Vehicle::connectFirmware() {
    m_setting = settingObject();
    if (!m_setting) {
        qWarning() << "[carscreen] Setting singleton unavailable";
        return;
    }
    bool ok = true;
    ok &= bool(connect(m_setting, SIGNAL(iLLLightStatus(bool)), this, SLOT(onFirmwareLights(bool))));
    ok &= bool(connect(m_setting, SIGNAL(carReverseStatus(bool)), this, SLOT(onReverse(bool))));
    // radars and reverse: decoded from the CAN box frames (onCanFrame); the firmware's v2 decoder
    // reports the rear sensors as "front" and has no reverse signal.
    qDebug() << "[carscreen] vehicle signals connected:" << ok;
    // the raw-frame signal is declared with "unsigned char*" or "uchar*" depending on the moc input: try both
    const bool raw = connect(m_setting, SIGNAL(carRawDataSig(unsigned char*,int)), this, SLOT(onRaw(unsigned char*,int)), Qt::DirectConnection)
                  || connect(m_setting, SIGNAL(carRawDataSig(uchar*,int)), this, SLOT(onRawU(uchar*,int)), Qt::DirectConnection);
    qDebug() << "[carscreen] raw CAN signal connected:" << raw;
    // v2 firmware: no decoded vehicle data; tap the raw MCU protocol stream instead.
    const bool hc = connect(m_setting, SIGNAL(onHcProtocol(HcProtocolWrapper)), this, SLOT(onHc(HcProtocolWrapper)),
                            Qt::DirectConnection);
    connect(m_setting, SIGNAL(refreshTime()), this, SLOT(onRefreshTime()), Qt::DirectConnection);
    fprintf(stderr, "[carscreen] MCU protocol tap connected: %d\n", int(hc));
    m_acc = SettingProxy::getSettingInstance()->getAccState();
}

// CAN box frames (RZC protocol, W-CCC/CIC box "BMW- 4.00"), decoded from the 11/12 recordings:
// full reference, with what is confirmed or only likely: docs/trames-can.md
//   0x24 state      d[1]: 0x02 lights, 0x04 reverse gear, 0x80 parking sensors active (set by the reverse gear,
//                   cleared by the car's PDC button or speed, like the stock radar view)
//   0x22 / 0x23     REAR / FRONT sensors (as the firmware's own decoder and ReverseView use them):
//                   bytes = left outer, left inner, right outer, right inner (ReverseView::drawRadar
//                   draws FL_<0><1>, FR_<3><2>); 0 nothing, 1 closest .. 6, >6 no reading
//   0x35 car info   [0] lights (04 low beam; NOT the engine) [1] speed km/h [2..3] range km [4..5] engine rpm
//                   (0 = stopped) [6] outside (x/2-40 °C) [7..9] odometer km [11] fuel litres
//   0x36 car clock  yy mm dd hh mm ss (local time)
// Copy of the frame log in the NVM: a USB key present at start-up is not always seen (12/12: a whole test
// session lost), the collector copies these files whenever a key shows up, in this session or a later one.
// Two files of 512 kB (box.log, then box_prev.log: about 1.5 h of driving). Lines are kept in RAM and
// appended every 2 s by open/append/close (Vehicle::flushBoxLog): v24 kept the file open and lost
// everything after 12-24 s on the car (the open file stops reaching the NVM; trace.log, reopened at
// each line, kept working).
static const qint64 kBoxLogMax = 512 * 1024;
static QByteArray s_boxPending;

static double uptimeS() {   // same clock as /proc/uptime (collector's mem.log, dmesg)
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

void Vehicle::flushBoxLog() {
    static bool header = false;
    if (!header) {
        header = true;
        s_boxPending.prepend(QStringLiteral("=== demarrage de l'accueil %1 (uptime %2 s)\n")
                             .arg(QDateTime::currentDateTime().toString(Qt::ISODate)).arg(uptimeS(), 0, 'f', 1).toUtf8());
    }
    if (s_boxPending.isEmpty()) return;
    const QString path = Config::dir() + QStringLiteral("/box.log");
    if (QFileInfo(path).size() > kBoxLogMax) {
        QFile::remove(Config::dir() + QStringLiteral("/box_prev.log"));
        QFile::rename(path, Config::dir() + QStringLiteral("/box_prev.log"));
    }
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Append)) return;   // kept in RAM, next try in 2 s
    f.write(s_boxPending);
    f.close();
    s_boxPending.clear();
}

void Vehicle::onCanFrame(int cmd, const QByteArray &data) {
    const unsigned char *d = reinterpret_cast<const unsigned char *>(data.constData());
    const int n = data.size();
    // Log for the protocol analysis (looking for the engine temperature...): every frame that changes,
    // with the time, 0x35 included in full (rpm, speed: ~3 lines/s, ~650 kB/h, collected on the USB key).
    if (m_lastFrame.value(cmd) != data) {
        m_lastFrame.insert(cmd, data);
        if (s_boxPending.size() < kBoxLogMax) {   // NVM not writable: bounded in RAM
            char line[160];
            snprintf(line, sizeof line, "%.1f %s 0x%02x ", uptimeS(),
                     qPrintable(QTime::currentTime().toString(QStringLiteral("HH:mm:ss"))), cmd);
            s_boxPending += line;
            s_boxPending += data.toHex();
            s_boxPending += '\n';
        }
        fprintf(stderr, "[box] %s 0x%02x %s\n", qPrintable(QTime::currentTime().toString(QStringLiteral("HH:mm:ss"))),
                cmd, data.toHex().constData());
    }
    // sensor levels: 0 nothing, 1 closest .. 6; other codes (9 seen once mid-manoeuvre) = no reading
    auto lv = [](unsigned char x) { return x > 6 ? 0 : int(x); };
    switch (cmd) {
    case 0x24:
        // lights here too: this frame comes before the clock (0x36), so the ambiance never flashes
        // to dusk/day between "clock set" and the firmware's iLLLightStatus (seen 11/12 evening)
        if (n >= 2) { onBoxLights(d[1] & 0x02); onReverse(d[1] & 0x80); }
        break;
    case 0x22:   // stored left to right on screen
        if (n >= 4) onRearRadar(lv(d[0]), lv(d[1]), lv(d[3]), lv(d[2]));
        break;
    case 0x23:
        if (n >= 4) onFrontRadar(lv(d[0]), lv(d[1]), lv(d[3]), lv(d[2]));
        break;
    case 0x35: {
        if (n < 12) break;
        const int odo = (d[7] << 16) | (d[8] << 8) | d[9];
        const int range = (d[2] << 8) | d[3];
        static QElapsedTimer lastLog;
        if (!lastLog.isValid() || lastLog.elapsed() > 60000) {   // decoded summary once a minute
            lastLog.start();
            fprintf(stderr, "[box] 0x35 %s : odo %d km, range %d km, rpm %d, ext %.1f C, fuel %d L\n",
                    data.toHex().constData(), odo, range, (d[4] << 8) | d[5], d[6] / 2.0 - 40, d[11]);
        }
        // d[4..5]: engine rpm (~917 at idle, 0 the moment the engine is switched off)
        const int rpm = (d[4] << 8) | d[5];
        const int running = rpm > 300 ? 1 : rpm == 0 ? 0 : m_engine;
        if (running >= 0 && running != m_engine) {
            const bool known = m_engine >= 0;
            m_engine = running;
            fprintf(stderr, "[box] moteur %s (%d tr/min)\n", running ? "en marche" : "coupe", rpm);
            csTrace(running ? "engine:on" : "engine:off");
            if (known) emit engineChanged(running);
        }
        if (odo > 1000) {
            setMetric(QStringLiteral("odometer_km"), odo);
            if (!m_tripOdo) m_tripOdo = odo;   // first odometer of the trip (1 km resolution)
            setMetric(QStringLiteral("trip_km"), odo - m_tripOdo);
        }
        if (range > 0) setMetric(QStringLiteral("range_km"), range);
        if (d[11] > 0) setMetric(QStringLiteral("fuel_l"), d[11]);
        setMetric(QStringLiteral("outside_c"), d[6] / 2.0 - 40);
        break;
    }
    case 0x36: {
        // The head unit clock starts at 1970; CarPlay may set it later. Set it once from the
        // car, and only if nothing else did (no fight with CarPlay). RAM only, reboot resets it.
        if (n < 6 || m_clockSet || QDate::currentDate().year() >= 2020) break;
        const QDateTime car(QDate(2000 + d[0], d[1], d[2]), QTime(d[3], d[4], d[5]));
        if (!car.isValid() || car.date().year() < 2020) break;
        struct timeval tv;
        tv.tv_sec = car.toTime_t();
        tv.tv_usec = 0;
        const int rc = settimeofday(&tv, nullptr);
        fprintf(stderr, "[box] clock set from the car: %s (rc %d)\n", qPrintable(car.toString(Qt::ISODate)), rc);
        if (rc == 0) {
            m_clockSet = true;
            csTrace("box:clock");
            emit metricsChanged();   // dates (carnet milestones, reminders) can now be trusted
        }
        break;
    }
    }
}

void Vehicle::setMetric(const QString &key, double v) {
    if (m_metrics.contains(key) && qFuzzyCompare(m_metrics.value(key) + 1.0, v + 1.0)) return;
    m_metrics.insert(key, v);
    emit metricsChanged();
}

// The firmware's own lights signal only until the CAN box has spoken: both disagreed briefly at start-up
// (11/12 evening: dark -> light -> dark flicker)
QString Vehicle::lightsFile() {
    return Config::dir() + QStringLiteral("/lights");
}

void Vehicle::onBoxLights(bool on) {
    m_boxLights = true;
    if (on == m_lights && QFile::exists(lightsFile())) return;
    QFile f(lightsFile());
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(on ? "1\n" : "0\n");
    onLights(on);
}

void Vehicle::onFirmwareLights(bool on) {
    if (!m_boxLights) onLights(on);
}

void Vehicle::onLights(bool on) {
    if (on == m_lights) return;
    m_lights = on;
    emit lightsChanged(on);
}

void Vehicle::onReverse(bool on) {
    if (on == m_reverse) return;
    m_reverse = on;
    fprintf(stderr, "[box] reverse %d\n", int(on));
    emit reverseChanged(on);
}

void Vehicle::onFrontRadar(int a, int b, int c, int d) {
    const QList<int> v = QList<int>() << a << b << c << d;
    if (v == m_front) return;
    m_front = v;
    emit radarChanged(m_front, m_rear);
}

void Vehicle::onRearRadar(int a, int b, int c, int d) {
    const QList<int> v = QList<int>() << a << b << c << d;
    if (v == m_rear) return;
    m_rear = v;
    emit radarChanged(m_front, m_rear);
}

void Vehicle::onRaw(unsigned char *data, int len) {
    // Frame layout from the BMW CAN box is not documented yet: log it for offline decoding.
    if (!m_canLog || !data || len <= 0 || m_canLog->size() > 8 * 1024 * 1024) return;
    QByteArray line = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")).toLatin1();
    line += ' ';
    line += QByteArray(reinterpret_cast<const char *>(data), len).toHex();
    line += '\n';
    m_canLog->write(line);
    m_canLog->flush();
}

void Vehicle::onRawU(uchar *data, int len) { onRaw(data, len); }

// Diagnostic tap: print each MCU "car" message when its content changes, plus a periodic
// summary of every message type seen. Goes to stderr (the launcher log), never to flash.
void Vehicle::onHc(const HcProtocolWrapper &w) {
    static QMutex mutex;
    static QHash<qint64, QByteArray> last;
    static QHash<qint64, int> counts;
    static QElapsedTimer clock;
    QMutexLocker lock(&mutex);
    if (!clock.isValid()) clock.start();
    const qint64 t = clock.elapsed();
    if (w.type == 3 && w.payload) {
        const HcCarRaw *c = static_cast<const HcCarRaw *>(w.payload);
        const qint64 key = (qint64(3) << 40) | (qint64(c->cmd & 0xffff) << 16) | (c->sub & 0xffff);
        counts[key]++;
        QByteArray hex;
        if (c->data && c->len > 0) hex = QByteArray(reinterpret_cast<const char *>(c->data), qMin<int>(c->len, 128)).toHex();
        if (last.value(key) != hex || !last.contains(key)) {
            last.insert(key, hex);
            fprintf(stderr, "[can] t=%lld cmd=%d sub=%d len=%d %s\n", t, c->cmd, c->sub, int(c->len), hex.constData());
        }
    } else {
        counts[(qint64(w.type & 0xff) << 40) | (w.sub & 0xffff)]++;
    }
    static qint64 lastSummary = 0;
    if (t - lastSummary > 10000) {
        lastSummary = t;
        QByteArray sum;
        for (auto it = counts.constBegin(); it != counts.constEnd(); ++it)
            sum += QByteArray::number(it.key() >> 40) + ":" + QByteArray::number((it.key() >> 16) & 0xffff) + "/"
                   + QByteArray::number(it.key() & 0xffff) + "=" + QByteArray::number(it.value()) + " ";
        fprintf(stderr, "[can-summary] t=%lld %s\n", t, sum.constData());
    }
}

void Vehicle::onRefreshTime() {
    fprintf(stderr, "[time] refreshTime -> %s\n", qPrintable(QDateTime::currentDateTime().toString(Qt::ISODate)));
}

void Vehicle::pollAcc() {
    Setting *s = SettingProxy::getSettingInstance();
    if (!s) return;
    bool acc = s->getAccState();
    if (acc == m_acc) return;
    m_acc = acc;
    // the goodbye screen hangs on this: logged to learn what the car sends when it is switched off
    fprintf(stderr, "[acc] %s contact %s (getAccState)\n", qPrintable(QTime::currentTime().toString(QStringLiteral("HH:mm:ss"))),
            acc ? "mis" : "coupe");
    csTrace(acc ? "acc:on" : "acc:off");
    if (acc) { m_trip.start(); m_tripOdo = 0; }
    emit accChanged(acc);
}

#include "vehicle.moc"
