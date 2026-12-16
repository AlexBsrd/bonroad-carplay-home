// LD_PRELOAD for the stock home render (stockhome.cpp): the offscreen Qt platform has a fixed 800x600
// screen and the stock home sizes itself from the screen; report the head unit's 1920x720 instead.
#include <QRect>

static QRect headUnit() { return QRect(0, 0, 1920, 720); }

#define EXPORT extern "C" __attribute__((visibility("default")))
EXPORT QRect _ZNK7QScreen8geometryEv(const void *) { return headUnit(); }                 // QScreen::geometry()
EXPORT QRect _ZNK7QScreen17availableGeometryEv(const void *) { return headUnit(); }       // QScreen::availableGeometry()
EXPORT QRect _ZNK7QScreen15virtualGeometryEv(const void *) { return headUnit(); }         // QScreen::virtualGeometry()
EXPORT QRect _ZNK14QDesktopWidget14screenGeometryEi(const void *, int) { return headUnit(); }
EXPORT QRect _ZNK14QDesktopWidget17availableGeometryEi(const void *, int) { return headUnit(); }
