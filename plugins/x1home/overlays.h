// Process-wide services started with the plugin (they outlive the home view):
//  - VolumeHook: replaces the stock volume popup (ComVolumeView) with a glass HUD
//  - Goodbye:    "Au revoir" screen with the trip summary when the ignition goes off
//  - FrenchFix:  complete French catalogue layered over the stock one
#pragma once
#include <QElapsedTimer>
#include <QImage>
#include <QPointer>
#include <QTranslator>
#include <QWidget>

class QAbstractSlider;
class QTimer;

class VolumeHud : public QWidget {
    Q_OBJECT
public:
    explicit VolumeHud(QWidget *parent);
public slots:
    void setLevel(int value);
    void setRange(int min, int max);
protected:
    void paintEvent(QPaintEvent *) override;
private slots:
    void onFrame();
private:
    int m_value = 0, m_min = 0, m_max = 40;
    qreal m_shown = 0;          // animated level
    QElapsedTimer m_since;      // time since last change
    QTimer *m_frame;
};

class VolumeHook : public QObject {
    Q_OBJECT
public:
    static void install();
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private:
    explicit VolumeHook(QObject *parent);
    void hook(QWidget *stock);
    QPointer<QWidget> m_stock;
    QPointer<VolumeHud> m_hud;
};

// Parking sensors, shown by the home while the reverse gear is engaged (CAN box 0x24 bit 0x80).
// Levels per sensor: 0 nothing, 1 closest .. 6 farthest (stock images RL_<outer><inner>: level 1
// is one red band against the car, 6 is six green bands).
class RadarView : public QWidget {
    Q_OBJECT
public:
    // one view for the whole UI, on the layer above the activities (like the stock ReverseView,
    // BaseControlPrivate::showReverseView -> getUIHerarchy(0)): shown over CarPlay too
    static void install(QWidget *fallbackParent);
    explicit RadarView(QWidget *parent);
public slots:
    void onReverse(bool on);
    void refresh() { update(); }
protected:
    void paintEvent(QPaintEvent *) override;
private:
    void drawSensors(QPainter &p, const QPointF &c, const QList<int> &levels, bool rear);
    QImage m_car;   // top view: the firmware's own (:/image/car_0.png, libcomviews) if registered
};

// Notification over everything, CarPlay included (UI layer 0, like the radar view): slides in at the top,
// stays 5 s, never takes a touch. First use: each thousand km (carnet milestone). Later: frost warning...
class Toast : public QWidget {
    Q_OBJECT
public:
    static void install(QWidget *fallbackParent);
    static void notify(int icon, const QString &title, const QString &text);   // icon: Icons::Kind
    static int shown();             // notifications so far (tests)
    static QString lastTitle();
protected:
    void paintEvent(QPaintEvent *) override;
private slots:
    void onFrame();
    void onMilestone(int km);
    void onMetrics();   // frost warning
    void checkNotifyFile();
private:
    explicit Toast(QWidget *parent);
    bool m_frostWarned = false;
    int m_icon = 0;
    QString m_title, m_text;
    QElapsedTimer m_clock;
    QTimer *m_frame;
};

class GoodbyeView : public QWidget {
    Q_OBJECT
public:
    explicit GoodbyeView(QWidget *parent = nullptr);
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
private slots:
    void onFrame();
private:
    QImage m_bg, m_carOn, m_carOff, m_refl, m_shadow;
    QPoint m_shadowOffset;
    QString m_summary;
    QElapsedTimer m_clock;
    QTimer *m_frame;
};

class Goodbye : public QObject {
    Q_OBJECT
public:
    static void install();
private slots:
    void onAcc(bool on);
private:
    explicit Goodbye(QObject *parent);
    QPointer<GoodbyeView> m_view;
};

class FrenchFix : public QObject {
    Q_OBJECT
public:
    static void install();
protected:
    bool eventFilter(QObject *o, QEvent *e) override;
private slots:
    void apply();
private:
    explicit FrenchFix(QObject *parent);
    QTranslator m_tr;
    bool m_loaded = false, m_active = false, m_busy = false;
};
