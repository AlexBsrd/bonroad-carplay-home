#include <QCoreApplication>
#include <QMetaObject>
#include <QMetaMethod>
#include <dlfcn.h>
#include <cstdio>
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    void *h = dlopen(argv[1], RTLD_LAZY | RTLD_GLOBAL);
    if (!h) { printf("dlopen: %s\n", dlerror()); return 1; }
    for (int i = 2; i < argc; ++i) {
        const QMetaObject *mo = (const QMetaObject *)dlsym(h, argv[i]);
        if (!mo) { printf("no %s\n", argv[i]); continue; }
        printf("== %s (%s) methods=%d props=%d\n", mo->className(), argv[i], mo->methodCount(), mo->propertyCount());
        for (int m = mo->methodOffset(); m < mo->methodCount(); ++m) {
            QMetaMethod mm = mo->method(m);
            const char *k = mm.methodType() == QMetaMethod::Signal ? "SIGNAL" : mm.methodType() == QMetaMethod::Slot ? "slot" : "method";
            printf("  %-6s %s\n", k, mm.methodSignature().constData());
        }
        for (int p = mo->propertyOffset(); p < mo->propertyCount(); ++p)
            printf("  prop   %s %s\n", mo->property(p).typeName(), mo->property(p).name());
    }
    return 0;
}
