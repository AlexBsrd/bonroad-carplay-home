// Stroke icons drawn with QPainter (24×24 design grid), so no image assets are needed.
#pragma once
#include <QColor>
#include <QRectF>

class QPainter;

namespace Icons {
enum Kind { Play, Sliders, Wrench, Thermometer, Warning, Check, ChevronLeft, Volume, VolumeMute, Snowflake };
void draw(QPainter &p, Kind k, const QRectF &r, const QColor &c);
}
