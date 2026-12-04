#include "beat_gate.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QQuickWindow>
#include <QWaylandCompositor>
#include <QWaylandSurface>

static qint64 nowNs()
{
    static QElapsedTimer clock = [] { QElapsedTimer t; t.start(); return t; }();
    return clock.nsecsElapsed();
}

BeatGate::BeatGate(QObject *parent) : QObject(parent)
{
    m_timer.setSingleShot(true);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QChronoTimer::timeout, this, &BeatGate::released);
    bool ok = false;
    const int lead = qEnvironmentVariableIntValue("NAOMI_BEAT_LEAD_US", &ok);   // для подбора; 0 — после приёма кадра
    if (ok && lead >= 0 && lead < 8000)
        m_leadNs = qint64(lead) * 1000;
}

void BeatGate::attach(QQuickWindow *window, QWaylandCompositor *compositor)
{
    if (!compositor)
        return;
    m_window = window;
    connect(compositor, &QWaylandCompositor::surfaceCreated, this, [this](QWaylandSurface *surface) {
        connect(surface, &QWaylandSurface::redraw, this, [this] { m_clientNs = nowNs(); });
    });
    window->installEventFilter(this);
    // поток отрисовки: сцена сверена — кадр «в пути», пока экран его не принял (frameSwapped: у eglfs_kms с
    // прослойкой kmsflip обмен буферов возвращается, когда экран принял кадр)
    connect(window, &QQuickWindow::afterSynchronizing, this, [this] { m_inFlight.store(true); }, Qt::DirectConnection);
    connect(window, &QQuickWindow::frameSwapped, this, [this] {
        const qint64 now = nowNs(), last = m_lastSwapNs.exchange(now);
        const qint64 gap = now - last;
        if (gap > 4000000 && gap < 12000000)   // соседние кадры: шаг экрана (медленно уточняется)
            m_periodNs.store((m_periodNs.load() * 15 + gap) / 16);
        m_inFlight.store(false);
        QMetaObject::invokeMethod(this, &BeatGate::released, Qt::QueuedConnection);
    }, Qt::DirectConnection);
    // кадр не состоялся (окно скрыто, экран погашен) — не держать просьбу вечно
    connect(window, &QQuickWindow::sceneGraphAboutToStop, this, [this] {
        m_inFlight.store(false);
        QMetaObject::invokeMethod(this, &BeatGate::released, Qt::QueuedConnection);
    }, Qt::DirectConnection);
}

bool BeatGate::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::UpdateRequest || watched != m_window || m_passing)
        return false;
    if (!m_inFlight.load())
        return false;
    if (nowNs() - m_clientNs > 100000000)
        return false;   // программы не рисуют: свой экран оболочки — как у Qt
    // прошлый кадр ещё идёт к экрану. Экран примет его через целое число шагов после прошлого приёма; просьбу
    // выполним за m_leadNs до этого — или сразу после приёма (released зовёт и frameSwapped), что наступит раньше
    const qint64 now = nowNs(), period = m_periodNs.load(), since = now - m_lastSwapNs.load();
    qint64 left = period - (since % period) - m_leadNs;
    if (since > 0 && since < 4 * period && m_leadNs > 0) {
        if (left < 150000)
            return false;   // такт вот-вот: ждать потока отрисовки осталось меньше, чем длится пересылка просьбы
        m_timer.setInterval(std::chrono::nanoseconds(left));
        m_timer.start();
    }
    m_held = true;
    return true;
}

void BeatGate::released()
{
    if (!m_held || (m_inFlight.load() && sender() != &m_timer))
        return;
    m_held = false;
    m_timer.stop();
    m_passing = true;
    QEvent request(QEvent::UpdateRequest);
    QCoreApplication::sendEvent(m_window, &request);
    m_passing = false;
}
