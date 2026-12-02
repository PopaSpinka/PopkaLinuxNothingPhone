// Счёт кадров без своего драйвера экрана (Nothing Phone 1, штатный eglfs_kms): моменты, когда кадр ушёл на панель.
// У eglfs_kms обмен буферов ждёт переключения кадра (vsync), поэтому frameSwapped окна — это и есть вывод кадра.
// Даёт то же, что давал eglfs_naomi (NaomiFrameSnapshot): к/с, интервалы, пропуски — «Настройкам» и HUD.
// Для замеров плавности (docs/SMOOTH.md): при NAOMI_FRAMESTATS=1 по просьбе — файл /tmp/naomi-frames.req —
// пишет все моменты кадров в /tmp/naomi-frames.txt (нс по CLOCK_MONOTONIC, по одному в строке) и стирает просьбу.
#pragma once

#include "naomi_display.h"

#include <QObject>
#include <QTimer>

#include <mutex>
#include <vector>

class QQuickWindow;

class FrameMeter : public QObject
{
    Q_OBJECT
public:
    explicit FrameMeter(QObject *parent = nullptr);
    void attach(QQuickWindow *window);
    bool attached() const { return m_window != nullptr; }
    void snapshot(NaomiFrameSnapshot *out);   // за последнюю секунду; поток интерфейса
    // Замер «строго» (есть файл /tmp/naomi-spin): оболочка рисует каждый период панели (ShellView крутит невидимую
    // точку) — тогда любая пауза длиннее 1,5 периода есть пропуск, без оговорок про покой
    bool spin() const { return m_spin; }

signals:
    void spinChanged();

private:
    void swapped();   // поток отрисовки
    void dump();

    static constexpr int kRing = 1 << 16;   // ≈ 9 минут при 120 к/с
    QQuickWindow *m_window = nullptr;
    std::mutex m_mutex;
    std::vector<qint64> m_ns;   // кольцо моментов кадров
    quint64 m_count = 0;        // кадров с запуска
    quint64 m_drops = 0;
    qint64 m_last = 0;
    double m_periodNs = 0;
    QTimer m_poll;
    bool m_spin = false;
};
