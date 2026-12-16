#include "theme.h"
#include "assets_data.h"
#include "config.h"
#include "debug.h"

#include <QFile>

#include <QFontDatabase>
#include <QHash>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QRadialGradient>
#include <QTransform>
#include <QVector>
#include <QtMath>
#include <cstring>

namespace Theme {

const QColor kText(0xF4, 0xF7, 0xFA);
const QColor kText2(0xC9, 0xD2, 0xDC);
const QColor kAccent(0x3D, 0x8B, 0xFF);
const QColor kAmber(0xF2, 0xA3, 0x3A);
const QColor kRed(0xFF, 0x6A, 0x5E);

static QString s_family[3] = {QStringLiteral("DroidSans"), QStringLiteral("DroidSans"), QStringLiteral("DroidSans")};
static QHash<QString, QImage> s_images;

// Bring-up switches: presence of a file in Config::dir() disables a risky feature
// (safe_font: keep the system font; safe_fx: no glass/reflection/shadow effects).
static bool flag(const char *name) {
    return QFile::exists(Config::dir() + QLatin1Char('/') + QLatin1String(name));
}

static const EmbeddedFile *find(const char *name) {
    for (const EmbeddedFile *f = kEmbedded; f->name; ++f)
        if (!std::strcmp(f->name, name)) return f;
    return nullptr;
}

void init() {
    static bool done = false;
    if (done) return;
    done = true;
    if (flag("safe_font")) { csTrace("theme:safe_font"); return; }
    const char *fonts[] = {"inter_light", "inter_regular", "inter_medium"};
    for (int i = 0; i < 3; ++i) {
        if (const EmbeddedFile *f = find(fonts[i])) {
            int id = QFontDatabase::addApplicationFontFromData(
                QByteArray::fromRawData(reinterpret_cast<const char *>(f->data), int(f->len)));
            QStringList fam = QFontDatabase::applicationFontFamilies(id);
            if (!fam.isEmpty()) s_family[i] = fam.first();
        }
    }
}

QImage asset(const char *name) {
    QString key = QString::fromLatin1(name);
    if (s_images.contains(key)) return s_images.value(key);
    QImage img;
    if (const EmbeddedFile *f = find(name)) img.loadFromData(f->data, int(f->len));
    img = img.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    s_images.insert(key, img);
    return img;
}

QImage baked(const QString &name) {
    const QByteArray n = name.toLatin1();
    const EmbeddedFile *f = find(n.constData());
    if (!f) return QImage();
    QImage img;
    img.loadFromData(f->data, int(f->len));
    if (img.isNull()) return img;
    return img.convertToFormat(img.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
}

void plainPanel(QPainter &p, const QRect &rect, qreal radius) {
    p.save();
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient fill(rect.topLeft(), rect.bottomLeft());
    fill.setColorAt(0, QColor(0x3A, 0x40, 0x48, 235));
    fill.setColorAt(1, QColor(0x22, 0x26, 0x2C, 235));
    QLinearGradient border(rect.topLeft(), rect.bottomLeft());
    border.setColorAt(0, QColor(255, 255, 255, 95));
    border.setColorAt(0.5, QColor(255, 255, 255, 30));
    border.setColorAt(1, QColor(255, 255, 255, 45));
    p.setPen(QPen(QBrush(border), 1.2));
    p.setBrush(fill);
    p.drawRoundedRect(QRectF(rect).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    p.restore();
}

QFont font(int px, int weight) {
    // each weight is its own family in the desktop TTFs ("Inter Light", "Inter", "Inter Medium")
    const int idx = weight <= Light ? 0 : weight >= Medium ? 2 : 1;
    QFont f(s_family[idx]);
    f.setPixelSize(px);
    f.setHintingPreference(QFont::PreferNoHinting);
    return f;
}

// Headlights only (11/12): day or night, the clock is not involved (it is 1970 until the car sends it).
// ponytail: Dawn/Dusk palettes are kept but no longer chosen.
Ambiance ambianceFor(bool lightsOn) {
    return lightsOn ? Night : Day;
}

Palette palette(Ambiance a) {
    switch (a) {
    case Dawn:
        return {QColor(0x14, 0x16, 0x22), QColor(0x0B, 0x0C, 0x12), QColor(255, 150, 110, 95), QColor(90, 120, 200, 90),
                QPointF(0.70, 0.05), QPointF(0.15, 0.90), "aube"};
    case Day:
        return {QColor(0x3A, 0x45, 0x52), QColor(0x17, 0x1C, 0x22), QColor(200, 225, 255, 90), QColor(255, 236, 210, 45),
                QPointF(0.35, 0.0), QPointF(0.85, 0.95), "jour"};
    case Dusk:
        return {QColor(0x16, 0x0E, 0x18), QColor(0x09, 0x09, 0x0E), QColor(240, 120, 60, 105), QColor(120, 70, 180, 80),
                QPointF(0.80, 0.10), QPointF(0.10, 0.85), "crepuscule"};
    case Night:
    default:
        return {QColor(0x07, 0x09, 0x0C), QColor(0x05, 0x06, 0x08), QColor(56, 120, 210, 128), QColor(214, 130, 60, 72),
                QPointF(0.35, 0.0), QPointF(0.85, 0.90), "nuit"};
    }
}

static void glow(QPainter &p, const QPointF &c, qreal rx, qreal ry, const QColor &col) {
    p.save();
    p.translate(c);
    p.scale(1.0, ry / rx);
    QRadialGradient g(QPointF(0, 0), rx);
    QColor clear = col;
    clear.setAlpha(0);
    g.setColorAt(0, col);
    g.setColorAt(1, clear);
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(QPointF(0, 0), rx, rx);
    p.restore();
}

static QImage upscale(const QImage &small, int W, int H);

// Only soft gradients: rendered at 1/4 resolution then upscaled (4x faster first frame).
QImage background(Ambiance a, const QSize &full) {
    const Palette pal = palette(a);
    const QSize size(qMax(1, full.width() / 4), qMax(1, full.height() / 4));
    QImage img(size, QImage::Format_ARGB32_Premultiplied);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient base(0, 0, 0, size.height());
    base.setColorAt(0, pal.top);
    base.setColorAt(1, pal.bottom);
    p.fillRect(img.rect(), base);
    const qreal w = size.width(), h = size.height();
    glow(p, QPointF(pal.glowAPos.x() * w, pal.glowAPos.y() * h), w * 0.32, h * 0.55, pal.glowA);
    glow(p, QPointF(pal.glowBPos.x() * w, pal.glowBPos.y() * h), w * 0.30, h * 0.50, pal.glowB);
    // studio floor: faint lighter band under the car + contact shadow
    QLinearGradient floor(0, h * 0.78, 0, h);
    floor.setColorAt(0, QColor(255, 255, 255, 0));
    floor.setColorAt(0.3, QColor(255, 255, 255, 11));
    floor.setColorAt(1, QColor(255, 255, 255, 0));
    p.fillRect(QRectF(0, h * 0.78, w, h * 0.22), floor);
    p.end();
    return upscale(img, full.width(), full.height());
}

// Large soft blur for the glass panels, done by hand: Qt 5.3's smooth QImage scaler
// (16x down / up) corrupted the heap on the head unit. Box-average down to 1/16,
// two 3x3 box passes, then a manual bilinear upscale. No Qt scaling involved.
static inline quint32 px(const QImage &img, int x, int y) {
    return reinterpret_cast<const quint32 *>(img.constScanLine(y))[x];
}

// Bilinear upscale by hand (Qt 5.3's smooth scaler corrupted the heap on the head unit),
// 8-bit fixed-point weights; indices always clamped in range.
static QImage upscale(const QImage &small, int W, int H) {
    const int sw = small.width(), sh = small.height();
    QVector<int> xi0(W), xi1(W), xw(W);
    for (int x = 0; x < W; ++x) {
        const qreal fx = (x + 0.5) * sw / qreal(W) - 0.5;
        int i0 = int(qFloor(fx));
        int w = int((fx - i0) * 256);
        if (i0 < 0) { i0 = 0; w = 0; }
        if (i0 > sw - 1) { i0 = sw - 1; w = 0; }
        xi0[x] = i0; xi1[x] = qMin(i0 + 1, sw - 1); xw[x] = qBound(0, w, 256);
    }
    QImage out(W, H, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < H; ++y) {
        const qreal fy = (y + 0.5) * sh / qreal(H) - 0.5;
        int j0 = int(qFloor(fy));
        int wy = int((fy - j0) * 256);
        if (j0 < 0) { j0 = 0; wy = 0; }
        if (j0 > sh - 1) { j0 = sh - 1; wy = 0; }
        wy = qBound(0, wy, 256);
        const int j1 = qMin(j0 + 1, sh - 1);
        const quint32 *r0 = reinterpret_cast<const quint32 *>(small.constScanLine(j0));
        const quint32 *r1 = reinterpret_cast<const quint32 *>(small.constScanLine(j1));
        quint32 *dst = reinterpret_cast<quint32 *>(out.scanLine(y));
        for (int x = 0; x < W; ++x) {
            const quint32 c00 = r0[xi0[x]], c01 = r0[xi1[x]], c10 = r1[xi0[x]], c11 = r1[xi1[x]];
            const int wx = xw[x];
            quint32 res = 0;
            for (int sh8 = 0; sh8 < 32; sh8 += 8) {
                const int a = (c00 >> sh8) & 0xff, b = (c01 >> sh8) & 0xff;
                const int c = (c10 >> sh8) & 0xff, d = (c11 >> sh8) & 0xff;
                const int top = a * (256 - wx) + b * wx;
                const int bot = c * (256 - wx) + d * wx;
                const int v = (top * (256 - wy) + bot * wy) >> 16;
                res |= quint32(qBound(0, v, 255)) << sh8;
            }
            dst[x] = res;
        }
    }
    return out;
}

QImage frost(const QImage &bgIn) {
    csTrace("frost:enter");
    const QImage bg = bgIn.format() == QImage::Format_ARGB32_Premultiplied
                          ? bgIn : bgIn.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const int W = bg.width(), H = bg.height();
    if (W < 1 || H < 1) return bg;
    const int B = 16;
    const int sw = qMax(1, W / B), sh = qMax(1, H / B);

    QImage small(sw, sh, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < sh; ++y) {
        quint32 *dst = reinterpret_cast<quint32 *>(small.scanLine(y));
        const int y0 = y * B, y1 = qMin(y0 + B, H);
        for (int x = 0; x < sw; ++x) {
            const int x0 = x * B, x1 = qMin(x0 + B, W);
            quint32 a = 0, r = 0, g = 0, b = 0, n = 0;
            for (int yy = y0; yy < y1; ++yy) {
                const quint32 *src = reinterpret_cast<const quint32 *>(bg.constScanLine(yy));
                for (int xx = x0; xx < x1; ++xx) {
                    const quint32 c = src[xx];
                    a += c >> 24; r += (c >> 16) & 0xff; g += (c >> 8) & 0xff; b += c & 0xff; ++n;
                }
            }
            dst[x] = n ? ((a / n) << 24) | ((r / n) << 16) | ((g / n) << 8) | (b / n) : 0;
        }
    }
    csTrace("frost:down");

    for (int pass = 0; pass < 2; ++pass) {
        const QImage tmp = small.copy();
        for (int y = 0; y < sh; ++y) {
            quint32 *dst = reinterpret_cast<quint32 *>(small.scanLine(y));
            for (int x = 0; x < sw; ++x) {
                quint32 a = 0, r = 0, g = 0, b = 0, n = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    const int yy = y + dy;
                    if (yy < 0 || yy >= sh) continue;
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int xx = x + dx;
                        if (xx < 0 || xx >= sw) continue;
                        const quint32 c = px(tmp, xx, yy);
                        a += c >> 24; r += (c >> 16) & 0xff; g += (c >> 8) & 0xff; b += c & 0xff; ++n;
                    }
                }
                dst[x] = ((a / n) << 24) | ((r / n) << 16) | ((g / n) << 8) | (b / n);
            }
        }
    }
    csTrace("frost:blur");

    QImage out = upscale(small, W, H);
    csTrace("frost:up");
    // a touch of brightness like iOS materials (plain fill, no scaling)
    QPainter p(&out);
    p.fillRect(out.rect(), QColor(255, 255, 255, 10));
    p.end();
    csTrace("frost:done");
    return out;
}

QPixmap glassPanel(const QImage &frosted, const QRect &rect, qreal radius, qreal tint) {
    QImage img(rect.size(), QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    if (flag("safe_fx")) {   // plain translucent panel: no path, clip or gradient stroke
        img.fill(QColor(255, 255, 255, int(255 * (tint + 0.08))));
        return QPixmap::fromImage(img);
    }
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath path;
    const QRectF r(0.5, 0.5, rect.width() - 1, rect.height() - 1);
    path.addRoundedRect(r, radius, radius);
    p.setClipPath(path);
    p.drawImage(0, 0, frosted, rect.x(), rect.y(), rect.width(), rect.height());
    p.fillRect(img.rect(), QColor(255, 255, 255, int(255 * tint)));
    // inner top highlight
    QLinearGradient hl(0, 0, 0, qMin<qreal>(radius * 1.4, rect.height()));
    hl.setColorAt(0, QColor(255, 255, 255, 34));
    hl.setColorAt(1, QColor(255, 255, 255, 0));
    p.fillRect(QRectF(0, 0, rect.width(), radius * 1.4), hl);
    p.setClipping(false);
    // border: brighter on top, fading down
    QLinearGradient border(0, 0, 0, rect.height());
    border.setColorAt(0, QColor(255, 255, 255, 95));
    border.setColorAt(0.5, QColor(255, 255, 255, 30));
    border.setColorAt(1, QColor(255, 255, 255, 45));
    p.setPen(QPen(QBrush(border), 1.2));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    p.end();
    return QPixmap::fromImage(img);
}

QImage car(bool lightsOn, int w) {
    if (w == 910) {   // pre-scaled by the bake (no smooth scaling at run time)
        const QImage b = baked(QString::fromLatin1(lightsOn ? "car_on_910" : "car_off_910"));
        if (!b.isNull()) return b;
    }
    QImage src = asset(lightsOn ? "car_on" : "car_off");
    if (src.isNull()) return src;
    return src.scaledToWidth(w, Qt::SmoothTransformation);
}

// Ground line through the wheel contacts on the 3/4 view (car picture 910 px wide).
static void groundLine(const QImage &car, qreal &k, qreal &c0, qreal &fx, qreal &rx) {
    const qreal s = car.width() / 910.0;
    const qreal fy = 448 * s, ry = 348 * s;
    fx = 391 * s;
    rx = 828 * s;
    k = (ry - fy) / (rx - fx);
    c0 = fy - k * fx;              // L(x) = c0 + k x
}

QImage reflection(const QImage &car) {
    if (flag("safe_fx")) return QImage();
    qreal k, c0, fx, rx;
    groundLine(car, k, c0, fx, rx);
    // fade with the height above the ground line (sheared gradient)
    QImage src = car.copy();
    {
        QPainter p(&src);
        p.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        p.setTransform(QTransform(1, k, 0, 1, 0, 0));
        QLinearGradient g(0, c0, 0, c0 - car.height() * 0.33);
        g.setColorAt(0, QColor(0, 0, 0, 62));
        g.setColorAt(1, QColor(0, 0, 0, 0));
        p.fillRect(QRectF(0, -car.height(), car.width(), car.height() * 3), g);
    }
    // mirror every column about L(x): (x, y) -> (x, 2L(x) - y)
    QImage out(car.width(), car.height() * 2, QImage::Format_ARGB32_Premultiplied);
    out.fill(Qt::transparent);
    QPainter q(&out);
    q.setRenderHint(QPainter::SmoothPixmapTransform);
    q.setTransform(QTransform(1, 2 * k, 0, -1, 0, 2 * c0));
    q.drawImage(0, 0, src);
    return out;   // draw at the car's top-left corner
}

QImage groundShadow(const QImage &car, QPoint *offset) {
    if (flag("safe_fx")) { if (offset) *offset = QPoint(); return QImage(); }
    qreal k, c0, fx, rx;
    groundLine(car, k, c0, fx, rx);
    const int pad = 120;
    QImage img(car.width() + 2 * pad, car.height() + 2 * pad, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal x0 = 40 * car.width() / 910.0;
    const qreal mx = (x0 + rx) / 2 + 30, my = c0 + k * mx - 6;
    const qreal len = qSqrt((rx - x0) * (rx - x0) + (k * (rx - x0)) * (k * (rx - x0))) + 160;
    p.translate(pad + mx, pad + my);
    p.rotate(qRadiansToDegrees(qAtan(k)));
    p.scale(1, 70.0 / len);
    QRadialGradient g(QPointF(0, 0), len / 2);
    g.setColorAt(0, QColor(0, 0, 0, 230));
    g.setColorAt(0.6, QColor(0, 0, 0, 150));
    g.setColorAt(1, QColor(0, 0, 0, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawEllipse(QPointF(0, 0), len / 2, len / 2);
    if (offset) *offset = QPoint(-pad, -pad);
    return img;
}

} // namespace Theme
