#include "thread_boost.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QFile>
#include <QQuickWindow>
#include <QTimer>

#include <atomic>
#include <csignal>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {

constexpr int kMax = 4;
std::atomic<int> g_tids[kMax];
std::atomic<bool> g_asked{false};

// SIGXCPU: какой-то поток с приоритетом занял процессор слишком надолго — снять приоритет со всех (понижать можно
// без прав). Только то, что разрешено в обработчике сигнала.
void demote(int)
{
    sched_param none{};
    for (auto &tid : g_tids)
        if (const int t = tid.load())
            syscall(SYS_sched_setscheduler, t, SCHED_OTHER, &none);   // в musl sched_setscheduler — заглушка
}

bool realtime(int tid, const char *name)
{
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.naomi.Phone"),
                                                    QStringLiteral("/org/naomi/Phone/Perf"),
                                                    QStringLiteral("org.naomi.Phone.Perf"),
                                                    QStringLiteral("RealtimeThread"));
    m << tid;
    const QDBusMessage reply = QDBusConnection::systemBus().call(m, QDBus::Block, 1000);
    if (reply.type() == QDBusMessage::ErrorMessage || !reply.arguments().value(0).toBool()) {
        qWarning("naomi.boost: %s (поток %d) — приоритет не дан: %s", name, tid, qPrintable(reply.errorMessage()));
        return false;
    }
    qInfo("naomi.boost: %s (поток %d) — кадр экрану вне очереди", name, tid);
    return true;
}

bool ask(int renderTid)
{
    // служба (naomid) даёт приоритет только тому, кто сам ограничил себе непрерывную работу
    rlimit limit{150000, 200000};   // мкс: сигнал и предел
    if (setrlimit(RLIMIT_RTTIME, &limit) != 0) {
        qWarning("naomi.boost: RLIMIT_RTTIME не задан — без приоритета");
        return true;
    }
    std::signal(SIGXCPU, demote);
    int n = 0;
    if (realtime(renderTid, "поток отрисовки"))
        g_tids[n++] = renderTid;
    else
        return false;   // служба ещё не поднялась — попросим снова, когда появится на шине
    // читатель событий экрана (eglfs_kms) — поток Qt без своего имени
    const QDir tasks(QStringLiteral("/proc/self/task"));
    for (const QString &tid : tasks.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile comm(tasks.filePath(tid) + "/comm");
        if (n < kMax && comm.open(QIODevice::ReadOnly) && comm.readAll().trimmed() == "QThread"
            && realtime(tid.toInt(), "читатель событий экрана"))
            g_tids[n++] = tid.toInt();
    }
    return true;
}

} // namespace

void boostDisplayThreads(QQuickWindow *window)
{
    QObject::connect(window, &QQuickWindow::frameSwapped, window, [window] {
        if (g_asked.exchange(true))
            return;
        const int tid = int(syscall(SYS_gettid));
        QMetaObject::invokeMethod(window, [window, tid] {
            if (ask(tid))
                return;
            auto *back = new QDBusServiceWatcher(QStringLiteral("org.naomi.Phone"), QDBusConnection::systemBus(),
                                                 QDBusServiceWatcher::WatchForRegistration, window);
            QObject::connect(back, &QDBusServiceWatcher::serviceRegistered, window, [back, tid] {
                if (ask(tid))
                    back->deleteLater();
            });
        }, Qt::QueuedConnection);
    }, Qt::DirectConnection);
}

// Главный поток оболочки пересылает касания программе. С обычным местом в очереди процессора его оттесняли потоки
// браузера (им поднят приоритет до nice −8, раздел 12): при листании по новому содержимому каждое восьмое касание
// ждало в оболочке дольше 3 мс (худшее 13) — страница под пальцем шла неровно (docs/SMOOTH.md, раздел 14).
// Здесь главному потоку — nice −10. Это очередь, а не мощность. SCHED_RESET_ON_FORK: программы и потоки, которые
// главный поток запустит, приоритет не наследуют. Право на −10 даёт naomid (Perf.HoldSmooth) чуть позже старта,
// поэтому две попытки. Выключить: NAOMI_NO_MAIN_BOOST=1
void boostMainThread(QObject *owner)
{
    if (qEnvironmentVariableIsSet("NAOMI_NO_MAIN_BOOST"))
        return;
    const int tid = int(syscall(SYS_gettid));
    auto raise = [tid] {
        if (getpriority(PRIO_PROCESS, id_t(tid)) <= -10)
            return;
        sched_param none{};
        syscall(SYS_sched_setscheduler, tid, SCHED_OTHER | SCHED_RESET_ON_FORK, &none);
        if (setpriority(PRIO_PROCESS, id_t(tid), -10) == 0)
            qInfo("naomi.boost: главный поток (поток %d) — касания программе вне очереди (nice -10)", tid);
    };
    QTimer::singleShot(1500, owner, raise);
    QTimer::singleShot(8000, owner, raise);
}
