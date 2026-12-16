/* Features disabled in the device's Qt 5.3.2 build (deduced from the exported
 * symbols of libQt5Widgets.so.5). They change QWidget's vtable layout, so they
 * MUST match for any plugin that subclasses QWidget. */
#ifndef QT_NO_WHEELEVENT
#define QT_NO_WHEELEVENT
#endif
#ifndef QT_NO_CONTEXTMENU
#define QT_NO_CONTEXTMENU
#endif
