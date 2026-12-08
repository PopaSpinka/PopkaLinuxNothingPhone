// naomi-watchd — связь телефона с часами PopkaWatch по Bluetooth LE (docs/WATCH.md). Служба пользователя
// (device/naomi-watch.service): BlueZ — на системной шине, оболочке — объект org.naomi.Watch на шине пользователя.
#include "watch.h"

#include "unix_signals.h"

#include <QCoreApplication>
#include <QDBusConnection>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName("naomi-watchd");
    if (!QDBusConnection::systemBus().isConnected() || !QDBusConnection::sessionBus().isConnected()) {
        qCritical("naomi-watchd: нет шины D-Bus (системной или пользователя)");
        return 1;
    }
    Watch watch;
    if (!watch.publish())
        return 1;
    auto *unixSignals = new UnixSignals(&app);
    QObject::connect(unixSignals, &UnixSignals::terminate, &app, &QCoreApplication::quit);
    qInfo("naomi-watchd: работаю — часы PopkaWatch");
    return app.exec();
}
