// naomid — телефон целиком: перезагрузить и выключить (кнопки в шторке телефона и в меню N рабочего стола — со
// вторым нажатием, docs/NAOMID.md, «Система»). Служба — root: systemd сам выполнит, оболочке (phablet) прав не нужно.
#pragma once

#include "bus_object.h"

class System : public BusObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Phone.System")

public:
    explicit System(QObject *parent = nullptr);

public slots:
    Q_SCRIPTABLE void Reboot();
    // перезагрузка в загрузчик (экран FASTBOOT MODE): для прошивки и пробы ядра с Mac командой fastboot
    Q_SCRIPTABLE void RebootBootloader();
    Q_SCRIPTABLE void PowerOff();
};
