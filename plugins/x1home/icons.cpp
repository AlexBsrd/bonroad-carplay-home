#include "icons.h"

#include <QPainter>
#include <QPainterPath>

namespace Icons {

void draw(QPainter &p, Kind k, const QRectF &r, const QColor &c) {
    p.save();
    p.translate(r.topLeft());
    p.scale(r.width() / 24.0, r.height() / 24.0);
    QPen pen(c, 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    QPainterPath path;
    switch (k) {
    case Play:
        path.moveTo(8, 5.5); path.lineTo(19, 12); path.lineTo(8, 18.5); path.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPath(path);
        break;
    case Sliders:
        p.drawLine(QPointF(4, 7), QPointF(14, 7)); p.drawLine(QPointF(18, 7), QPointF(20, 7));
        p.drawLine(QPointF(4, 17), QPointF(8, 17)); p.drawLine(QPointF(12, 17), QPointF(20, 17));
        p.drawEllipse(QPointF(16, 7), 2, 2); p.drawEllipse(QPointF(10, 17), 2, 2);
        break;
    case Wrench:
        path.moveTo(14.7, 6.3);
        path.cubicTo(13.2, 4.8, 10.6, 4.9, 9.3, 6.6);
        path.cubicTo(8.3, 7.9, 8.2, 9.8, 9.3, 11.7);
        path.lineTo(3, 18); path.lineTo(6, 21); path.lineTo(12.3, 14.7);
        path.cubicTo(14.2, 15.8, 16.1, 15.7, 17.4, 14.7);
        path.cubicTo(19.1, 13.4, 19.2, 10.8, 17.7, 9.3);
        path.lineTo(15.2, 11.8); path.lineTo(12.8, 11.2); path.lineTo(12.2, 8.8); path.closeSubpath();
        p.drawPath(path);
        break;
    case Thermometer:
        path.moveTo(14, 14.8); path.lineTo(14, 4);
        path.arcTo(QRectF(10, 2, 4, 4), 0, 180);
        path.lineTo(10, 14.8);
        path.arcTo(QRectF(8, 13, 8, 8), 120, 300);
        p.drawPath(path);
        break;
    case Warning:
        path.moveTo(12, 3.5); path.lineTo(21.5, 20); path.lineTo(2.5, 20); path.closeSubpath();
        p.drawPath(path);
        p.drawLine(QPointF(12, 9.5), QPointF(12, 14));
        p.setBrush(c);
        p.drawEllipse(QPointF(12, 17), 0.6, 0.6);
        break;
    case Check:
        p.drawEllipse(QPointF(12, 12), 9, 9);
        path.moveTo(8, 12); path.lineTo(11, 15); path.lineTo(16, 9);
        p.drawPath(path);
        break;
    case Snowflake:   // three branches, each with a small V at both ends
        for (int i = 0; i < 3; ++i) {
            p.save();
            p.translate(12, 12);
            p.rotate(i * 60);
            p.drawLine(QPointF(0, -9), QPointF(0, 9));
            for (int s = -1; s <= 1; s += 2) {
                p.drawLine(QPointF(0, s * 6), QPointF(-2.6, s * 8.6));
                p.drawLine(QPointF(0, s * 6), QPointF(2.6, s * 8.6));
            }
            p.restore();
        }
        break;
    case ChevronLeft:
        path.moveTo(15, 18); path.lineTo(9, 12); path.lineTo(15, 6);
        p.drawPath(path);
        break;
    case Volume:
    case VolumeMute:
        path.moveTo(4, 9.5); path.lineTo(8, 9.5); path.lineTo(12.5, 5.5); path.lineTo(12.5, 18.5);
        path.lineTo(8, 14.5); path.lineTo(4, 14.5); path.closeSubpath();
        p.drawPath(path);
        if (k == Volume) {
            p.drawArc(QRectF(10.5, 8.5, 7, 7), -60 * 16, 120 * 16);
            p.drawArc(QRectF(9, 5, 12, 14), -60 * 16, 120 * 16);
        } else {
            p.drawLine(QPointF(16, 9.5), QPointF(21, 14.5));
            p.drawLine(QPointF(21, 9.5), QPointF(16, 14.5));
        }
        break;
    }
    p.restore();
}

} // namespace Icons
