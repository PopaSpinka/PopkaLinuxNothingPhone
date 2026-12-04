// «Ядра не засыпают, пока на экране движение» (docs/SMOOTH.md, раздел 7).
// Экран телефона принимает кадр почти весь период (7,75 мс из 8,35), и на то, чтобы отдать следующий кадр,
// у оболочки остаётся около миллисекунды. Ядро процессора из глубокого сна просыпается 1,5 мс — и кадр
// опаздывает на целый период. Пока оболочка выводит кадры, просим службу (naomid, Perf.HoldAwake) держать ядра в
// мелком сне; движение кончилось — через полсекунды отпускаем. Когда экран стоит, не стоит ничего.
#pragma once

#include <QObject>
#include <QTimer>

#include <atomic>

class QQuickWindow;

class MotionHold : public QObject
{
    Q_OBJECT
public:
    explicit MotionHold(QObject *parent = nullptr);
    void attach(QQuickWindow *window);

private:
    void hold(bool on);
    void tick();

    std::atomic<quint32> m_frames{0};    // кадров выведено: считает поток отрисовки
    std::atomic<bool> m_moving{false};
    quint32 m_seen = 0;
    int m_quiet = 0;
    bool m_held = false;
    QTimer m_timer;
};
