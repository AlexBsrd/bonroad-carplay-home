// Home screen: the X1 in the middle, glass panels around it, intro animation
// (car in place as on the boot logo, headlights switching on, light sweep),
// time-of-day ambiance, reminders and the vehicle (service / alerts) page.
#pragma once
#include "theme.h"

#include <QDate>
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QPixmap>
#include <QStringList>
#include <QWidget>

class QTimer;
class VehiclePage;
class CarnetPanel;
class ServiceEditView;

class HomeView : public QWidget {
    Q_OBJECT
public:
    explicit HomeView(QWidget *parent = nullptr);
    void restartIntro();
    void releaseCaches();   // home hidden (CarPlay...): free the vehicle page / logbook caches
    void bake(Theme::Ambiance a, QHash<QString, QImage> &out);   // tools/bake.sh (preview only)
    static bool s_noBaked;  // compute path only (CARSCREEN_NOBAKED=1, bake)
    static int s_rebuilds;  // background rebuilds so far (tests)

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private slots:
    void onFrame();
    void onClock();
    void loadCar();
    void checkAmbiance();
    void onLights(bool on);
    void onMetrics();

private:
    enum Button { None, CarPlay, Settings, VehicleBtn, Pill };
    struct Panel { QRect rect; qreal radius; int delay; };

    void rebuild();                         // background, glass, car for current ambiance
    void layoutPanels();
    QStringList reminders() const;
    Button hit(const QPoint &p) const;
    void activate(Button b);
    qreal anim(int delay, int duration) const;   // eased 0..1 progress
    void drawCar(QPainter &p, int t);
    void drawTopBar(QPainter &p, qreal e);
    void drawLeft(QPainter &p, int t);
    void drawButtons(QPainter &p, int t);
    void drawBottom(QPainter &p, int t);
    void drawButton(QPainter &p, const QRect &r, const QString &label, int icon, bool primary, int badge);
    void drawAll(QPainter &p, int t);
    void drawPressed(QPainter &p);
    void drawVersion(QPainter &p);

    Theme::Ambiance m_amb = Theme::Night;
    int m_forcedAmb = -1;   // bake
    bool m_built = false;
    // background + ground shadow + reflection + car precomposed into one opaque pixmap:
    // one hardware blit per frame instead of four large alpha blends (DirectFB)
    QPixmap m_base;                         // background + shadow + reflection + car (lights off)
    QImage m_frost;
    QHash<QString, QPixmap> m_glass;        // keyed by panel name
    QImage m_carMask;                       // car alpha, clips the light sweep
    QImage m_band;                          // light sweep scratch buffer (band-sized, reused)
    QPixmap m_pxCarOn;                      // headlights fading in
    QRect m_carRect;
    QRect m_top, m_oil, m_trip, m_btnCarPlay, m_btnSettings, m_btnVehicle, m_pill, m_banner;

    QElapsedTimer m_clock;
    QTimer *m_frame = nullptr;
    QTimer *m_tick = nullptr;
    QTimer *m_ambTimer = nullptr;   // ambiance change confirmed after 3 s
    QString m_shownMinute;
    Button m_pressed = None;
    QStringList m_reminders;
    VehiclePage *m_vehicle = nullptr;
};

// Service schedule + alerts, opened from the "Véhicule" button.
class VehiclePage : public QWidget {
    Q_OBJECT
public:
    VehiclePage(QWidget *parent);
    void setBackground(const QImage &bg, const QImage &frost);
    void setBaked(Theme::Ambiance a);                       // precomputed backgrounds instead
    void bake(const QString &ambianceName, QHash<QString, QImage> &out);   // tools/bake.sh
    void open();
    void setTab(int tab);   // 0 = Entretien, 1 = Carnet
    void release();         // free every cache (rebuilt by prepare())

public slots:
    void prepare();         // glass panels (idle time after the home intro, or on first open)

protected:
    void paintEvent(QPaintEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;

private slots:
    void onFrame();
    void invalidate() { m_dirty = true; }

private:
    QRect tabRect(int i) const { return QRect(760 + i * 200, 34, 196, 60); }
    void buildCache();
    void paintChrome(QPainter &p);
    void paintTabs(QPainter &p);
    void paintSchedule(QPainter &p);
    void paintAlerts(QPainter &p);
    QImage m_bg;
    QImage m_frost;
    bool m_ready = false, m_dirty = true;
    QDate m_cacheDate;
    QPixmap m_glassLeft, m_glassAlert, m_glassBack, m_glassTabs;
    // pre-rendered page: chrome (background, header, tabs) per tab + the two panels;
    // the arrival animation only moves/fades these pixmaps
    QPixmap m_bgPix[2], m_pxSchedule, m_pxAlerts;   // background per tab (baked: with glass); header drawn live
    QString m_baked;                                // ambiance name when using baked backgrounds
    int m_tab = 0;
    CarnetPanel *m_carnet = nullptr;
    ServiceEditView *m_edit = nullptr;
    QList<QPair<QRect, QString> > m_rows;   // tappable service rows -> type id
    QElapsedTimer m_clock;
    QTimer *m_frame = nullptr;
};
