// naomid — «стол на полную» (docs/NAOMID.md, Perf; docs/DESKTOP.md, «Стол на полную»): пока рабочий стол смотрят
// (приставка, окно Mac), телефон — компьютер на питании, а не телефон: ядра не опускают частоту ниже середины и не
// уходят в глубокий сон, оболочка (стол, захват кадра, трансляция) и приложение Android на переднем плане — в поднятых группах
// планировщика, видеочип — на 625 МГц, защита
// процессора по нагреву корпуса — на 4 °C позже. Держит зовущий,
// пока он на шине; ушёл или упал — служба отпускает сама, при запуске — тоже (могла упасть, держа).
// Зачем: кадр стола — короткий всплеск работы раз в 13–17 мс, и регулятор частоты (schedutil) каждый раз начинает его
// с низкой частоты на малом ядре — отсюда редкие долгие кадры. Ускорителей Android в этом ядре нет (cpu_boost,
// msm_performance, WALT, uclamp не собраны), а его служба питания (libperfmgr) делает то же самое записью в те же
// файлы: пол частоты малых ядер у неё на касание — те же 1363200 (/vendor/etc/powerhint.json, INTERACTION).
#pragma once

#include "bus_object.h"

#include <QDBusContext>
#include <QDBusServiceWatcher>
#include <QFile>
#include <QSet>

class Gpu;

class Perf : public BusObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.naomi.Phone.Perf")
    Q_PROPERTY(bool Desk READ desk)   // режим держат
    Q_PROPERTY(bool Smooth READ smooth)   // «экран плавно» держат

public:
    explicit Perf(Gpu *gpu, QObject *parent = nullptr);
    bool desk() const { return prop("Desk").toBool(); }
    bool smooth() const { return prop("Smooth").toBool(); }

public slots:
    // держать «стол на полную» (true), пока зовущий на шине, или отпустить (false); зовущий — оболочка: её
    // процесс служба кладёт в поднятую группу планировщика (/dev/stune/shell)
    Q_SCRIPTABLE void HoldDesk(bool on);
    // «Экран плавно» (docs/SMOOTH.md): пока экран телефона горит, ядра не опускают частоту ниже ≈ 3/4 своей шкалы
    // (малые) и середины (большие), видеочип — ниже 450 МГц. Зачем: кадр интерфейса — короткая работа раз в 8,3 мс
    // (120 Гц), и регулятор schedutil каждый раз начинает её с низкой частоты — кадр не успевал к обновлению панели
    // (замер 2 декабря 2026: 159 пропусков на 5300 кадров → 15–25). Держит оболочка, пока экран включён; ушла с
    // шины или упала — служба отпускает сама. В покое цена мала: ядро без работы спит на любой частоте.
    Q_SCRIPTABLE void HoldSmooth(bool on);

private:
    void apply();
    void applySmooth();
    void floors(bool on);
    void awake(bool on);       // ядра без глубокого сна (PM QoS)
    void boostShell(bool on);
    void boostApps(bool on);   // приложение Android на переднем плане (top-app)
    void skin(bool on);
    Gpu *m_gpu;
    QSet<QString> m_holders, m_smoothHolders;
    QDBusServiceWatcher m_watch;
    uint m_shellPid = 0;
    QFile m_cpuLatency;        // открыт — запрос действует
};
