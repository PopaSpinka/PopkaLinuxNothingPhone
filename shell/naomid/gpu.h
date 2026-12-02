// naomid — видеочип (Nothing Phone 1: Adreno 642L, devfreq драйвера msm): нижняя граница частоты по просьбе (HoldFast), пока хоть один
// попросивший жив на шине; ушёл или упал — служба отпускает сама.
// Зачем: стол для приставки на Pi (docs/PI.md, «Анимации и след прозрачного»). Сам видеочип в покое стоит на 275 МГц
// из 625 и поднимает частоту, только когда занят долго, — анимация окна или меню (140–180 мс) кончается раньше: её
// первые кадры рисуются и упаковываются для кодера на самой низкой частоте (упаковка 5,5 мс против 3,0 на 500 МГц).
#pragma once

#include "bus_object.h"

#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QSet>

class Gpu : public BusObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Phone.Gpu")
    Q_PROPERTY(bool Fast READ fast)   // нижняя граница поднята (её держат)

public:
    explicit Gpu(QObject *parent = nullptr);
    bool fast() const { return prop("Fast").toBool(); }

public slots:
    // держать частоту не ниже 450 МГц (true), пока зовущий на шине, или отпустить (false)
    Q_SCRIPTABLE void HoldFast(bool on);

public:
    // «стол на полную» (Perf): наибольшая частота — поверх HoldFast
    void holdSmooth(bool on) { if (on) m_holders.insert(QStringLiteral("naomid.smooth")); else m_holders.remove(QStringLiteral("naomid.smooth")); apply(); }
    void holdTop(bool on);

private:
    void apply();
    QSet<QString> m_holders;
    bool m_top = false, m_topSet = false;
    QDBusServiceWatcher m_watch;
    qint64 m_lowest = -1, m_highest = -1;   // ступени частоты, Гц: своя без просьб — самая низкая
};
