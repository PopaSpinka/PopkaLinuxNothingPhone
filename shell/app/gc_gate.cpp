#include "gc_gate.h"

#include <QLoggingCategory>
#include <QQmlEngine>
#include <QQuickWindow>
#include <private/qv4engine_p.h>
#include <private/qv4mm_p.h>

#include <limits>

Q_LOGGING_CATEGORY(lcGc, "naomi.gc")

namespace {
GcGate *g_gate = nullptr;
constexpr int kTickMs = 250;
constexpr qint64 kWorthMs = 4000;     // движения меньше — мусора мало, уборку в покое не начинаем
// Страховка — по памяти, а не по времени: уборку на ходу разрешаем, когда память движка выросла на kMaxGrowBytes с
// начала запрета. По времени (90 с) она срабатывала в каждом долгом перетаскивании и при видео на столе — раз в
// полторы минуты шаги по 5–10 мс, один-два потерянных кадра, хотя мусора было мало (замер роста — в журнале:
// «выросла на … МБ»). Время осталось вторым пределом, на случай если счёт памяти чего-то не видит.
constexpr qint64 kMaxGrowBytes = 48ll << 20;
constexpr qint64 kMaxHoldMs = 20 * 60000;
}

GcGate::GcGate(QQmlEngine *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
{
    if (qgetenv("NAOMI_GC_GATE") == "0") {
        qCInfo(lcGc, "уборка памяти: как у движка (NAOMI_GC_GATE=0)");
        return;
    }
    m_timer.setInterval(kTickMs);
    connect(&m_timer, &QTimer::timeout, this, &GcGate::tick);
    g_gate = this;
}

GcGate::~GcGate()
{
    if (g_gate == this)
        g_gate = nullptr;
}

void GcGate::attach(QQuickWindow *window)
{
    connect(window, &QQuickWindow::frameSwapped, this, [this] { noteFrame(); }, Qt::DirectConnection);
}

void GcGate::frame()
{
    if (g_gate)
        g_gate->noteFrame();
}

// любой поток: только счёт; поток интерфейса будим один раз на начало движения
void GcGate::noteFrame()
{
    if (g_gate != this)
        return;
    m_frames.fetch_add(1, std::memory_order_relaxed);
    if (!m_moving.exchange(true))
        QMetaObject::invokeMethod(this, &GcGate::begin, Qt::QueuedConnection);
}

bool GcGate::running() const
{
    QV4::MemoryManager *mm = m_engine->handle()->memoryManager;
    return mm->gcStateMachine && mm->gcStateMachine->inProgress();
}

// Придержать — поднять оба порога, по которым движок решает «пора убирать» (MemoryManager::shouldRunGC — доля занятых
// ячеек после прошлой уборки; isAboveUnmanagedHeapLimit — память строк и массивов): с ними он уборку не начинает.
// Отпустить — вернуть пороги, как были. Поле gcBlocked для этого не годится: движок считает его признаком идущей
// уборки и ищет её рабочий стек — оболочка падала при первом же создании элемента (14 декабря 2026).
// Идущую уборку не трогаем: в конце она сама пересчитывает оба порога
namespace {
constexpr std::size_t kHugeSlots = std::numeric_limits<std::size_t>::max() / 1024;   // × 200 % — без переполнения
constexpr std::size_t kHugeLimit = std::numeric_limits<std::size_t>::max() / 8;      // × 3 / 2 — тоже
constexpr std::size_t kAbsurd = std::numeric_limits<std::size_t>::max() / (1u << 20);
}

// память движка: куски под объекты JS, большие объекты и то, что объекты держат снаружи (строки, массивы)
qint64 GcGate::memory() const
{
    QV4::MemoryManager *mm = m_engine->handle()->memoryManager;
    return qint64(mm->getAllocatedMem()) + qint64(mm->getLargeItemsMem()) + qint64(mm->unmanagedHeapSize);
}

void GcGate::block(bool on)
{
    QV4::MemoryManager *mm = m_engine->handle()->memoryManager;
    if (on) {
        if (running())
            return;
        if (mm->usedSlotsAfterLastFullSweep < kAbsurd) {
            m_slots = mm->usedSlotsAfterLastFullSweep;
            mm->usedSlotsAfterLastFullSweep = kHugeSlots;
        }
        if (mm->unmanagedHeapSizeGCLimit < kAbsurd) {
            m_limit = mm->unmanagedHeapSizeGCLimit;
            mm->unmanagedHeapSizeGCLimit = kHugeLimit;
        }
        m_blocked = true;
    } else if (m_blocked) {
        if (mm->usedSlotsAfterLastFullSweep >= kAbsurd)
            mm->usedSlotsAfterLastFullSweep = m_slots;
        if (mm->unmanagedHeapSizeGCLimit >= kAbsurd)
            mm->unmanagedHeapSizeGCLimit = m_limit;
        m_blocked = false;
    }
}

void GcGate::begin()
{
    m_seen = m_frames.load();
    m_quiet = 0;
    m_step.start();
    m_wasRunning = running();
    if (m_movedMs == 0)   // счёт мусора начат заново (после уборки) — память считаем от этого места
        m_base = memory();
    if (!m_released)
        block(true);
    m_timer.start();
}

void GcGate::tick()
{
    const quint32 now = m_frames.load();
    // движение — хотя бы 4 кадра за четверть секунды; часы и редкие перерисовки не в счёт
    const bool moving = now - m_seen >= 4;
    m_seen = now;
    const bool run = running();
    if (m_wasRunning && !run) {   // уборка кончилась — счёт мусора заново, страховка снята
        m_movedMs = 0;
        m_released = false;
        m_base = memory();
    }
    m_wasRunning = run;
    if (moving) {
        m_quiet = 0;
        m_movedMs += m_step.restart();
        const qint64 grown = memory() - m_base;
        if ((grown > kMaxGrowBytes || m_movedMs > kMaxHoldMs) && !m_released) {
            m_released = true;
            block(false);
            qCInfo(lcGc, "уборка памяти: за %lld с движения без перерыва память выросла на %.1f МБ — разрешена на ходу",
                   m_movedMs / 1000, grown / 1048576.0);
        } else if (!m_released) {
            block(true);   // заново: движок снимает запрет сам, когда кончает уборку
        }
        return;
    }
    m_step.restart();
    if (++m_quiet < 2)
        return;
    // покой: запрет снят; мусора накопилось — уборка сейчас, пока ничего не движется
    m_timer.stop();
    block(false);
    if (m_movedMs >= kWorthMs && !running()) {
        const qint64 movedMs = m_movedMs;
        m_movedMs = 0;
        m_released = false;
        if (++m_idleRuns % 20 == 1 || movedMs >= 30000)
            qCInfo(lcGc, "уборка памяти в покое: %d-я (движение %lld с, память выросла на %.1f МБ)", m_idleRuns,
                   movedMs / 1000, (memory() - m_base) / 1048576.0);
        m_engine->handle()->memoryManager->runGC();   // начало; дальше движок идёт шагами сам, через очередь событий
    }
    m_moving = false;
}
