// naomid — обновление системы без ядра (docs/UPDATE.md). Всю работу делает скрипт /usr/local/lib/naomi/naomi-update
// (device/naomi-update): он запускается отдельной службой systemd (systemd-run), чтобы пережить перезапуск naomid
// и не зависеть от её ограничений (домашняя папка только для чтения). Здесь — только зеркало его состояния из
// /var/lib/naomi/update/ на шину и три просьбы: проверить, поставить, вернуть как было.
// Ядро не обновляется никогда: оно закреплено и ставится с Mac командой tools/kernel (docs/KERNEL.md); про новое
// ядро здесь только сообщается (KernelNew).
// Автопроверка: раз в час смотрим, прошли ли сутки с прошлой проверки; сама проверка ничего не ставит.
#pragma once

#include "bus_object.h"

#include <QFileSystemWatcher>
#include <QTimer>

class Update : public BusObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Phone.Update")
    // idle, checking, installing (и возврат), reboot (поставлено или возвращено — нужна перезагрузка), failed
    Q_PROPERTY(QString State READ state)
    Q_PROPERTY(QString Phase READ phase)             // что делается сейчас, словами
    Q_PROPERTY(int Done READ done)                   // поставлено пакетов…
    Q_PROPERTY(int Total READ total)                 // …из
    Q_PROPERTY(int Count READ count)                 // сколько пакетов ждёт обновления
    Q_PROPERTY(int Important READ important)         // сколько среди них важных программ (загрузка, сеть) и пробных версий
    Q_PROPERTY(qlonglong Checked READ checked)       // когда проверяли (с эпохи), 0 — ни разу
    Q_PROPERTY(qlonglong LastUpdate READ lastUpdate) // когда ставили
    Q_PROPERTY(QString Error READ error)
    Q_PROPERTY(QString Result READ result)           // итог проверки после перезагрузки или возврата
    Q_PROPERTY(qlonglong ResultAt READ resultAt)
    Q_PROPERTY(QVariantList Packages READ packages)  // { name, from, to, origin, important, pre, action }
    Q_PROPERTY(QVariantList News READ news)          // известия Nura edge: { date, title, fresh }
    Q_PROPERTY(QString KernelVersion READ kernelVersion)
    Q_PROPERTY(bool KernelOurs READ kernelOurs)      // правка заряда в работающем ядре есть
    Q_PROPERTY(bool KernelPinned READ kernelPinned)  // версия ядра закреплена в /etc/apk/world
    Q_PROPERTY(QString KernelNew READ kernelNew)     // версия ядра новее в репозитории системы; "" — нет
    Q_PROPERTY(QString QtNew READ qtNew)             // вышел новый Qt: ставится с Mac вместе с движком и оболочкой; "" — нет
    Q_PROPERTY(qlonglong RollbackAt READ rollbackAt) // когда сделана копия для возврата, 0 — копии нет
    Q_PROPERTY(bool AutoCheck READ autoCheck)

public:
    explicit Update(QObject *parent = nullptr);

    QString state() const { return prop("State").toString(); }
    QString phase() const { return prop("Phase").toString(); }
    int done() const { return prop("Done").toInt(); }
    int total() const { return prop("Total").toInt(); }
    int count() const { return prop("Count").toInt(); }
    int important() const { return prop("Important").toInt(); }
    qlonglong checked() const { return prop("Checked").toLongLong(); }
    qlonglong lastUpdate() const { return prop("LastUpdate").toLongLong(); }
    QString error() const { return prop("Error").toString(); }
    QString result() const { return prop("Result").toString(); }
    qlonglong resultAt() const { return prop("ResultAt").toLongLong(); }
    QVariantList packages() const { return prop("Packages").toList(); }
    QVariantList news() const { return prop("News").toList(); }
    QString kernelVersion() const { return prop("KernelVersion").toString(); }
    bool kernelOurs() const { return prop("KernelOurs").toBool(); }
    bool kernelPinned() const { return prop("KernelPinned").toBool(); }
    QString kernelNew() const { return prop("KernelNew").toString(); }
    QString qtNew() const { return prop("QtNew").toString(); }
    qlonglong rollbackAt() const { return prop("RollbackAt").toLongLong(); }
    bool autoCheck() const { return prop("AutoCheck").toBool(); }

public slots:
    Q_SCRIPTABLE void Check();
    Q_SCRIPTABLE void Install();
    Q_SCRIPTABLE void Rollback();
    Q_SCRIPTABLE void SetAutoCheck(bool on);

private:
    void load();
    void run(const QStringList &args);
    void autoTick();

    QFileSystemWatcher m_watch;
    QTimer m_reload;   // скрипт пишет файлы пачкой — читаем один раз, когда утихнет
    QTimer m_auto;
};
