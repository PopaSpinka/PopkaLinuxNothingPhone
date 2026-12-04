// Счёт кадров без своего драйвера экрана (Nothing Phone 1, штатный eglfs_kms): моменты, когда кадр ушёл на панель.
// У eglfs_kms обмен буферов ждёт переключения кадра (vsync), поэтому frameSwapped окна — это и есть вывод кадра.
// Даёт то же, что давал eglfs_naomi (NaomiFrameSnapshot): к/с, интервалы, пропуски — «Настройкам» и HUD.
// Для замеров плавности (docs/SMOOTH.md): при NAOMI_FRAMESTATS=1 по просьбе — файл /tmp/naomi-frames.req —
// пишет все моменты кадров в /tmp/naomi-frames.txt (нс по CLOCK_MONOTONIC, по одному в строке) и стирает просьбу.
#pragma once

#include "naomi_display.h"

#include <QObject>
#include <QTimer>

#include <atomic>
#include <mutex>
#include <vector>

class QQuickWindow;
class QWaylandCompositor;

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
    // Настоящая частота экрана по моментам кадров (среднее по парам соседних кадров); 0 — кадров ещё мало. У этого
    // экрана она не 120, а около 119,75 Гц: браузеру нужна точная, иначе его такт кадров расходится с экраном
    // (docs/SMOOTH.md, раздел 8)
    double measuredHz();
    // Кадры окон программ (docs/SMOOTH.md, «Счётчик кадров окна»): момент, когда программа отдала оболочке новый
    // кадр. Только при NAOMI_FRAMESTATS=1; по просьбе пишутся рядом, в /tmp/naomi-commits.txt. Сравнение с
    // моментами вывода показывает, кто пропустил кадр: программа (не отдала к сроку) или оболочка (не вывела).
    void watch(QWaylandCompositor *compositor);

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
    // Этапы кадра оболочки (поток отрисовки), по шесть моментов на кадр: начало и конец сверки сцены, начало и
    // конец отрисовки, видеочип закончил (только с файлом /tmp/naomi-glfinish: ждём его нарочно), вывод. Только при NAOMI_FRAMESTATS=1; пишутся в /tmp/naomi-stages.txt.
    std::vector<qint64> m_stage;
    qint64 m_now[5] = {};
    std::atomic<bool> m_finish{false};
    // «Что видит глаз» (docs/DIAG.md): при файле /tmp/naomi-probe после отрисовки читается строка пикселей кадра.
    // На ней — линейка тестовой страницы (device/webtest/scroll.html): полосы кода Грея, из них — положение
    // страницы в пикселях экрана. По кадру на строку в /tmp/naomi-probe.txt: момент вывода и положение (−1 — линейки
    // на экране нет). Так видны рывки, которых счёт кадров не видит: кадр вышел в срок, а страница в нём не сдвинулась
    // или сдвинулась вдвое.
    std::atomic<bool> m_probe{false};
    std::vector<qint32> m_pos;
    qint32 m_nowPos = -1;
    qint32 readRuler();
    // То же для любой страницы (docs/DIAG.md, «Глаз на настоящем сайте»): при файле /tmp/naomi-probe-col с каждого
    // кадра читаются четыре столбца пикселей; при выгрузке по ним считается, на сколько строк картинка сдвинулась
    // от кадра к кадру (/tmp/naomi-shift.txt: момент конца отрисовки, сдвиг, уверенность).
    std::atomic<bool> m_probeCol{false};
    std::vector<uchar> m_cols;      // кольцо: kColFrames записей по kColBytes, только поток отрисовки
    std::vector<qint64> m_colTime;
    quint64 m_colCount = 0;
    void readColumns();
    void dumpShifts();
    quint64 m_stageCount = 0;
    std::vector<qint64> m_client;   // кольцо моментов кадров программ
    quint64 m_clientCount = 0;
    quint64 m_drops = 0;
    qint64 m_last = 0;
    double m_periodNs = 0;
    double m_gapSum = 0;        // сумма пауз между соседними кадрами без пропуска, нс
    quint64 m_gapCount = 0;
    QTimer m_poll;
    bool m_spin = false;
};
