// naomid — интернет по кабелю через Малинку (docs/DESKTOP.md, «Интернет по кабелю»). Телефон на кабеле — сеть
// (usb0, телефон 172.16.42.1, тот, кто на кабеле, — 172.16.42.2). Если через него есть интернет (Малинка пересылает
// пакеты; Mac — нет), сюда ставится маршрут в интернет главнее Wi-Fi и DNS через кабель. Проверка — пингом через
// кабель: сразу после подключения и раз в минуту, пока кабель вставлен. Интернета через кабель нет или выбор
// «Wi-Fi» — маршрута нет, всё идёт по Wi-Fi. Wi-Fi не выключается: он запасной путь.
// Кабель и маршруты — по событиям netlink, без опроса; таймер — только проверка интернета, пока кабель вставлен.
#pragma once

#include "bus_object.h"

#include <QTimer>

class QProcess;
class QSocketNotifier;

class Cable : public BusObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Phone.Cable")
    Q_PROPERTY(bool Dock READ dock)          // кабель вставлен, на том конце сеть
    Q_PROPERTY(bool Enabled READ enabled)    // интернет по кабелю разрешён («Настройки» → «Сеть»)
    Q_PROPERTY(bool Active READ active)      // интернет сейчас идёт по кабелю
    // off — выбран Wi-Fi; unplugged — кабеля нет; checking — проверяю; cable — по кабелю; none — через кабель
    // интернета нет (идёт Wi-Fi)
    Q_PROPERTY(QString State READ state)

public:
    explicit Cable(QObject *parent = nullptr);
    ~Cable() override;

    bool dock() const { return prop("Dock").toBool(); }
    bool enabled() const { return prop("Enabled").toBool(); }
    bool active() const { return prop("Active").toBool(); }
    QString state() const { return prop("State").toString(); }

public slots:
    // разрешить интернет по кабелю или нет; выбор хранится здесь и переживает перезагрузку
    Q_SCRIPTABLE void SetEnabled(bool on);

private:
    void update();          // состояние из ядра → свойства; кабель появился или пропал — проверка или уборка
    void check();           // есть ли интернет через кабель; итог — маршрут поставить или убрать
    void probe(int n);      // пинг адреса номер n через кабель
    void routeUp();
    void routeDown();
    void publish();

    int m_netlink = -1;
    QSocketNotifier *m_notifier = nullptr;
    QTimer m_settle;        // события netlink идут пачкой (маршруты, адреса) — перечитать один раз после них
    QTimer m_again;         // следующая проверка, пока кабель вставлен
    QProcess *m_ping = nullptr;
    bool m_carrier = false;
    bool m_checked = false; // после подключения кабеля хоть одна проверка закончилась
    bool m_ok = false;      // её итог
    int m_early = 0;        // сколько ранних проверок после подключения уже было
};
