// «Уборка памяти — не во время движения» (docs/SMOOTH.md, «Уборка памяти JS»).
// Движок QML убирает мусор JS в потоке интерфейса шагами; часть шагов не делится (обход всего дерева объектов сцены)
// и занимает 11–18 мс — дольше кадра и телефона (8,3 мс), и стола на мониторе (13,3 мс). Запускает уборку сам движок,
// когда накопился мусор, — а копится он как раз в движении (обработчики мыши и пальца, привязки): уборка приходилась
// на середину перетаскивания окна, раз в ~14 с, по два-три поздних кадра (14 декабря 2026, замер — docs/DESKTOP.md).
// Здесь: пока идут кадры (экран телефона или стол), пороги запуска уборки подняты — движок её не начинает; движение кончилось —
// начинаем её сами, в покое. Уже идущую уборку не трогаем. Страховка: память движка выросла на 48 МБ
// (или движение без перерыва 20 минут) — запрет снимается до конца ближайшей уборки.
// Счёт кадров — как у MotionHold; таймер идёт только в движении.
// Выключить: NAOMI_GC_GATE=0 в окружении оболочки.
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <atomic>

class QQmlEngine;
class QQuickWindow;

class GcGate : public QObject
{
    Q_OBJECT
public:
    explicit GcGate(QQmlEngine *engine, QObject *parent = nullptr);
    ~GcGate() override;
    void attach(QQuickWindow *window);   // экран телефона: кадры считает поток отрисовки
    static void frame();                 // кадр стола (DesktopScreen::render)

private:
    void noteFrame();
    void begin();
    void tick();
    void block(bool on);
    bool running() const;
    qint64 memory() const;

    QQmlEngine *m_engine;
    std::atomic<quint32> m_frames{0};
    std::atomic<bool> m_moving{false};
    quint32 m_seen = 0;
    int m_quiet = 0;
    bool m_blocked = false;     // пороги подняты нами
    std::size_t m_slots = 0, m_limit = 0;   // какими были
    bool m_released = false;    // страховка сработала: до конца уборки не запрещаем
    qint64 m_movedMs = 0;       // сколько движения накопилось с прошлой уборки
    bool m_wasRunning = false;
    int m_idleRuns = 0;         // для журнала
    qint64 m_base = 0;          // память движка после прошлой уборки (memory())
    QElapsedTimer m_step;
    QTimer m_timer;
};
