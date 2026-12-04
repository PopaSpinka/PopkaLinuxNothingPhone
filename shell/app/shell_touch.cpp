#include "shell_touch.h"

#include <QSaveFile>
#include <QTouchEvent>
#include <QWaylandClient>
#include <QWaylandSurface>
#include <QtWaylandCompositor/private/qwaylandtouch_p.h>

#include <qpa/qwindowsysteminterface_p.h>

#include <ctime>
#include <wayland-server-core.h>
#include <dlfcn.h>
#include <vector>

namespace {
constexpr int kRing = 1 << 14;
struct Sent { qint64 kernelUs; qint64 sentNs; };   // время ядра (0 — не нашлось) и момент пересылки
std::vector<Sent> ring;   // поток интерфейса: и запись, и выгрузка
quint64 ringCount = 0;
const bool recording = qEnvironmentVariableIntValue("NAOMI_FRAMESTATS") > 0;
}

void ShellTouch::dump()
{
    QSaveFile out(QStringLiteral("/tmp/naomi-touch.txt"));
    if (!out.open(QIODevice::WriteOnly))
        return;
    QByteArray text;
    const quint64 have = qMin<quint64>(ringCount, kRing);
    for (quint64 i = have; i > 0; --i) {
        const Sent &s = ring[(ringCount - i) % kRing];
        text += QByteArray::number(s.kernelUs) + ' ' + QByteArray::number(s.sentNs) + '\n';
    }
    out.write(text);
    out.commit();
}

// Время ядра для события Qt (мкс, CLOCK_MONOTONIC) или 0. Qt ставит на событие момент, когда прочёл сообщение
// тачскрина (миллисекунды своего счётчика); прослойка kmsflip помнит для каждого сообщения этот момент и время ядра
static qint64 kernelTime(quint64 qtMs)
{
    using Lookup = qint64 (*)(qint64, qint64);
    static const Lookup lookup = reinterpret_cast<Lookup>(dlsym(RTLD_DEFAULT, "naomi_touch_frame_time"));
    if (!lookup)
        return 0;
    // начало счётчика Qt по CLOCK_MONOTONIC, нс
    static const qint64 startNs = [] {
        timespec ts{};
        clock_gettime(CLOCK_MONOTONIC, &ts);
        return qint64(ts.tv_sec) * 1000000000 + ts.tv_nsec - QWindowSystemInterfacePrivate::eventTime.nsecsElapsed();
    }();
    const qint64 queuedNs = startNs + qint64(qtMs) * 1000000;   // событие поставлено в очередь в эту миллисекунду
    return lookup(queuedNs - 500000, queuedNs + 1100000);
}

void ShellTouch::sendFullTouchEvent(QWaylandSurface *surface, QTouchEvent *event)
{
    const qint64 kernelUs = kernelTime(event->timestamp());
    // программе — время ядра в миллисекундах (Wayland точнее не передаёт); не нашлось — момент чтения, как у Qt
    // Запас: метка на 2 мс позже времени ядра. Касание идёт до движка браузера 2–7 мс, а его выравнивание прокрутки
    // (ScrollPredictor) берёт положение пальца «5 мс назад» и при опоздании больше ~4 мс недодаёт шаг — рывок.
    // С запасом он смотрит на 7 мс назад. Цена — страница на 2 мс дальше от пальца (docs/SMOOTH.md, раздел 8)
    static const qint64 leadUs = qEnvironmentVariableIsSet("NAOMI_TOUCH_LEAD_US")
            ? qBound(0, qEnvironmentVariableIntValue("NAOMI_TOUCH_LEAD_US"), 8000) : 2000;
    m_eventTime = kernelUs ? quint64((kernelUs + leadUs + 500) / 1000) : event->timestamp();
    if (recording) {
        if (ring.empty())
            ring.resize(kRing);
        timespec ts{};
        clock_gettime(CLOCK_MONOTONIC, &ts);
        ring[ringCount++ % kRing] = {kernelUs, qint64(ts.tv_sec) * 1000000000 + ts.tv_nsec};
    }
    QWaylandTouch::sendFullTouchEvent(surface, event);   // зовёт sendTouchPointEvent на каждую точку
    m_eventTime = 0;
    // Программе — сразу. Qt Wayland копит исходящее и отправляет, когда цикл событий оболочки собирается ждать; а
    // оболочка после касания часто уходит готовить кадр и ждёт поток отрисовки — касание лежало в буфере до 19 мс
    if (surface && surface->client())
        wl_client_flush(surface->client()->client());
}

// как у QWaylandTouch, только время — события, а не пересылки
uint ShellTouch::sendTouchPointEvent(QWaylandSurface *surface, int id, const QPointF &position, Qt::TouchPointState state)
{
    if (!m_eventTime || !surface)
        return QWaylandTouch::sendTouchPointEvent(surface, id, position, state);
    auto *d = static_cast<QWaylandTouchPrivate *>(QObjectPrivate::get(this));
    const uint32_t time = uint32_t(m_eventTime);
    switch (state) {
    case Qt::TouchPointPressed:
        return d->sendDown(surface, time, id, position);
    case Qt::TouchPointMoved:
        d->sendMotion(surface->client(), time, id, position);
        break;
    case Qt::TouchPointReleased:
        return d->sendUp(surface->client(), time, id);
    default:
        break;
    }
    return 0;
}
