// "Carnet" tab of the vehicle page: summary (odometer, pace, tyres, last oil change),
// scrollable timeline of the logbook and a touch dialog to add an entry.
#pragma once
#include <QDate>
#include <QElapsedTimer>
#include <QImage>
#include <QPixmap>
#include <QImage>
#include <QWidget>

class QTimer;

class AddEntryView : public QWidget {
    Q_OBJECT
public:
    AddEntryView(QWidget *parent, const QImage &frost);
    void open();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
private:
    QRect panel() const;
    QRect typeRect(int i) const;
    QRect keyRect(int i) const;
    QPixmap m_glass;
    QImage m_frost;
    int m_type = 0;           // index in Carnet::types()
    int m_km = 0;
    bool m_typed = false;     // first key replaces the prefilled value
    QDate m_date;
    QRect m_pressed;
};

// Interval editor for one service type (km and/or months), opened from the "Entretien" tab.
class ServiceEditView : public QWidget {
    Q_OBJECT
public:
    ServiceEditView(QWidget *parent, const QImage &frost);
    void open(const QString &type, const QString &label);
signals:
    void saved();
protected:
    void paintEvent(QPaintEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
private:
    QRect panel() const { return QRect(330, 70, 1260, 580); }
    QRect minus(int row) const;
    QRect plus(int row) const;
    QRect chip(int row, int i) const;
    QPixmap m_glass;
    QString m_type, m_label;
    int m_km = 0, m_months = 0;
};

class CarnetPanel : public QWidget {
    Q_OBJECT
public:
    CarnetPanel(QWidget *parent);
    void setFrost(const QImage &frost, const QPoint &origin);   // origin of this widget in the frost image
    void open();
    void release();   // free the cached layers, glass and dialog glass (setFrost rebuilds)
    void paintGlass(QPainter &p, const QPoint &origin) const;   // cards + timeline glass (bake)
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void resizeEvent(QResizeEvent *) override;
private slots:
    void onChanged();
    void onFrame();
    void buildCache();
private:
    int contentHeight() const;
    void invalidate();
    void paintStatic(QPainter &p, qreal t);
    void paintRows(QPainter &p, int x, int y, int w, int top, int bottom);
    QRect timelineRect() const { return QRect(444, 0, 1428, 568); }
    QRect listRect() const { return timelineRect().adjusted(24, 92, -24, -16); }
    QPixmap m_static, m_rowsImg;     // cached layers once the intro is over (hardware blit)
    bool m_cached = false;
    QRect addRect() const { return QRect(timelineRect().right() - 220, 18, 196, 56); }
    QPixmap m_cards[3], m_timeline;
    QImage m_frost;
    AddEntryView *m_add = nullptr;
    qreal m_scroll = 0;
    int m_pressY = -1;
    qreal m_pressScroll = 0;
    bool m_dragged = false;
    QElapsedTimer m_clock;
    QTimer *m_frame;
};
