// naomid — сотовая сеть через ModemManager (org.freedesktop.ModemManager1; модем в телефоне один — первый
// объект .../Modem/N): состояние, сила сигнала, оператор. (В LinuxPhone источником был oFono Ubuntu Touch.)
// По сигналам свойств модема; путь модема меняется при его перезапуске — следим за появлением и пропажей объектов.
// Выключатель модема (плитка «модем» в шторке): выключен — модем отключён (Enable(false)): не ищет сеть;
// Wi-Fi и Bluetooth работают. Выбор помнится (/var/lib/naomi/state/cell.conf) и ставится модему заново, когда он
// появился (перезагрузка, перезапуск ModemManager).
#pragma once

#include "bus_object.h"

#include <QDBusObjectPath>
#include <QTimer>

class Cell : public BusObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Phone.Cell")
    // off (модем выключен), nosim, searching, registered, roaming, unregistered, denied, unknown
    Q_PROPERTY(QString State READ state)
    Q_PROPERTY(int Strength READ strength)    // 0…100
    Q_PROPERTY(QString Operator READ op)
    Q_PROPERTY(bool Enabled READ enabled)     // выбор пользователя: модем включён

public:
    explicit Cell(QObject *parent = nullptr);

    QString state() const { return prop("State").toString(); }
    int strength() const { return prop("Strength").toInt(); }
    QString op() const { return prop("Operator").toString(); }
    bool enabled() const { return prop("Enabled").toBool(); }

public slots:
    Q_SCRIPTABLE void SetEnabled(bool on);   // включить или выключить модем; помнится

private slots:
    void onChanged(const QString &iface, const QVariantMap &changed, const QStringList &invalidated);
    void onObjects();   // модем появился или пропал

private:
    void findModem();
    void refresh();
    void apply();   // выбор — модему (Enable)
    void none(const QString &state);

    QString m_modem;    // путь объекта модема; пусто — модема нет
    QTimer m_refresh;   // несколько изменений подряд — одно перечитывание
};
