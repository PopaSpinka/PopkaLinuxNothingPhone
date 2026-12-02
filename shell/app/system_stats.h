// «Настройки» → «о телефоне» и «нагрузка»: модель, система, батарея, тепло, сети, экран, память, процессор,
// видеочип (в QML — naomiSystem). Всё — с самого устройства: /proc, /sys и вопросы NetworkManager и ModemManager
// (nmcli, mmcli — отдельными процессами, оболочку не держат); прав не нужно, служба naomid тут ни при чём.
// Загрузка и трафик — за время между двумя замерами: экран зовёт sample() раз в 3 с, пока открыт; первый замер
// их ещё не знает (−1). Сети — ответ на вопрос, заданный прошлым замером.
#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QVariantMap>

#include <atomic>

class SystemStats : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    // memUsed, memTotal (байты), cpuLoad (0…100 или −1), cores, freqs [ГГц по кластерам: малые, большие, главное],
    // gpuMhz (0 — неизвестно), nets [{kind: wifi | cable | mobile, iface, ip}], rxRate, txRate (байт/с или −1);
    // model, soc, os, kernel (строки); battery {present, percent, status: charging | discharging | full | idle,
    // currentMa, volts, tempC, cycles}; cpuC, skinC (°C; −1 — датчика нет); screen {width, height (пиксели), hz};
    // wifi {ssid, signal 0…100} (ssid пуст — не подключён); cell {state: nosim | off | searching | registered |
    // unknown, operator, signal}
    // Замер — в фоновом потоке: чтение датчиков тепла у ядра медленное (десятки мс на все), в потоке интерфейса
    // оно давало замирание раз в 3 с (docs/SMOOTH.md). refresh() — попросить; ответ придёт сигналом sampled.
    // Пока прошлый замер идёт, новая просьба пропускается.
    Q_INVOKABLE void refresh();

signals:
    void sampled(const QVariantMap &data);

private:
    QVariantMap sample(const QVariantMap &screen, const QVariantMap &wifi, const QVariantMap &cell);   // фоновый поток

    void askNetworks();   // nmcli и mmcli — в фоне; ответ ляжет в m_wifi и m_cell

    QVariantMap m_static;   // модель, чип, система, ядро — читаются один раз
    QVariantMap m_wifi{{"ssid", QString()}, {"signal", 0}};
    QVariantMap m_cell{{"state", QStringLiteral("unknown")}, {"operator", QString()}, {"signal", 0}};
    bool m_asking = false;
    std::atomic<bool> m_sampling{false};
    quint64 m_cpuBusy = 0, m_cpuAll = 0;
    quint64 m_rx = 0, m_tx = 0;
    QElapsedTimer m_since;
};
