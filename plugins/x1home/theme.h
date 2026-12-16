// Look of the carscreen UI: embedded assets, time-of-day ambiances and the
// "liquid glass" helpers. Everything expensive (blur, glass panels) is rendered
// once into pixmaps so that animations only blit.
#pragma once
#include <QColor>
#include <QFont>
#include <QImage>
#include <QPixmap>

// The head unit's vendor Qt 5.3.2 has a 24-byte QPixmap (stock: 16). sdk qpixmap.h is
// patched to match; building against an unpatched header would corrupt the heap.
static_assert(sizeof(QPixmap) == 24, "sdk qpixmap.h must match the head unit's QPixmap (24 bytes)");
#include <QImage>
#include <QPoint>
#include <QRectF>
#include <QString>

class QPainter;

namespace Theme {

enum Ambiance { Dawn, Day, Dusk, Night };

struct Palette {
    QColor top, bottom;       // base vertical gradient
    QColor glowA, glowB;      // large soft lights (top-left, bottom-right)
    QPointF glowAPos, glowBPos;
    const char *name;
};

void init();                              // fonts + images, call once
Ambiance ambianceFor(bool lightsOn);
Palette palette(Ambiance a);

QImage asset(const char *name);           // decoded embedded image (cached for the process lifetime)
// Precomputed (baked) image from assets/baked, decoded on each call, NOT cached: full-screen backgrounds
// are 5.5 MB once decoded. Null if not embedded. See tools/bake.sh.
QImage baked(const QString &name);
enum Weight { Light = 25, Regular = 50, Medium = 57 };
QFont font(int px, int weight = Regular);   // Inter Light/Regular/Medium, px size

// Full-screen background (no UI) for an ambiance, and its frosted (blurred) copy.
QImage background(Ambiance a, const QSize &size);
QImage frost(const QImage &bg);

// A glass panel cut from the frosted background, with tint, inner highlight and border.
QPixmap glassPanel(const QImage &frosted, const QRect &rect, qreal radius, qreal tint = 0.07);
// Same look without the frosted background (dialogs over the dimmed page): painted, no blur.
void plainPanel(QPainter &p, const QRect &rect, qreal radius);

// Car pictures (lights off / on) and their floor reflection, scaled to width w.
QImage car(bool lightsOn, int w);
QImage reflection(const QImage &car);           // same size ×2 tall, draw at the car's top-left
QImage groundShadow(const QImage &car, QPoint *offset);   // contact shadow, offset from the car's top-left

extern const QColor kText, kText2, kAccent, kAmber, kRed;
}
