#include "thread_boost.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QFile>
#include <QQuickWindow>
#include <QTimer>

#include <atomic>
#include <QCoreApplication>
#include <cerrno>
#include <cstring>
#include <ctime>
#include <chrono>
#include <csignal>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace {

constexpr int kMax = 4;
std::atomic<int> g_tids[kMax];
std::atomic<bool> g_asked{false};
std::atomic<bool> g_again{false};   // приоритет уже снимала страховка — возвращаем (см. ask)
std::atomic<long long> g_demotedAt{0};   // когда сработала страховка (часы steady_clock); 0 — приоритет на месте

// Пометка SCHED_RESET_ON_FORK в вызове обязательна: приоритет дан службой с этой пометкой (naomid, perf.cpp), а
// снять её без прав ядро не даёт — вызов без неё возвращал «нельзя» (EPERM), приоритет оставался, и через 50 мс
// после сигнала ядро убивало оболочку (14 декабря 2026). Строка в журнал — прямым write: в обработчике сигнала
// больше ничего нельзя.
// SIGXCPU: какой-то поток с приоритетом занял процессор слишком надолго — снять приоритет со всех (понижать можно
// без прав). Только то, что разрешено в обработчике сигнала.
void demote(int)
{
    sched_param none{};
    for (auto &tid : g_tids)
        if (const int t = tid.load())
            syscall(SYS_sched_setscheduler, t, SCHED_OTHER | SCHED_RESET_ON_FORK, &none);   // в musl — заглушка
    static const char note[] = "naomi.boost: поток с приоритетом работал без перерыва 150 мс — приоритет снят со всех\n";
    if (write(STDERR_FILENO, note, sizeof note - 1) < 0) {}
    g_demotedAt.store(std::chrono::steady_clock::now().time_since_epoch().count());
}

// Своя «доля» работы потока у планировщика (sched_setattr, поле sched_runtime; в musl обёртки нет). Права не
// нужны: политика обычная, nice — тот, что уже разрешён.
bool setSlice(int tid, int nice, quint64 sliceNs)
{
    struct {
        quint32 size, policy;
        quint64 flags;
        qint32 nice;
        quint32 priority;
        quint64 runtime, deadline, period;
    } attr{};
    attr.size = sizeof attr;
    attr.policy = SCHED_OTHER;
    attr.nice = nice;
    attr.runtime = sliceNs;
    if (syscall(SYS_sched_setattr, tid, &attr, 0) == 0)
        return true;
    if (errno != EPERM)
        return false;
    // «нельзя» — у потока стоит пометка «детям не передавать» (её без прав не снять): повторяем, оставив её
    attr.flags = 0x01;   // SCHED_FLAG_RESET_ON_FORK
    return syscall(SYS_sched_setattr, tid, &attr, 0) == 0;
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

// Возврат приоритета после страховки (again): ядро хранит счёт непрерывной работы потока и обнуляет его, только
// когда поток с приоритетом просыпается после сна. У потока, с которого приоритет сняли, счёт так и стоит выше
// 150 мс — поставь предел 150 мс до того, как поток с приоритетом хоть раз поспит, и сигнал придёт в ту же
// миллисекунду (14 декабря 2026 так и было: «дан — снят» каждые 10 с). Поэтому при возврате сначала приоритет,
// а предел сигнала (ядро после сигнала само отодвинуло его на секунду) — через 0,3 с, когда счёт уже обнулён.
bool ask(int renderTid, bool again)
{
    // служба (naomid) даёт приоритет только тому, кто сам ограничил себе непрерывную работу
    const rlimit limit{150000, 200000};   // мкс: сигнал и предел
    if (again) {
        QTimer::singleShot(300, qApp, [limit] { setrlimit(RLIMIT_RTTIME, &limit); });
    } else if (setrlimit(RLIMIT_RTTIME, &limit) != 0) {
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
        // Кадры идут чаще, чем панель способна показать (между кадрами меньше 3 мс при периоде 8,3 мс), — значит,
        // их никто не ждёт: панель погашена, Qt кадр ей не отдаёт и следующий рисует сразу. Поток отрисовки тогда
        // работает без единого сна — 60–80 мс подряд по замеру tools/rt-watch, а на 200 мс ядро убивает оболочку
        // (предел RLIMIT_RTTIME; docs/DIAG.md, «Оболочку убивало ядро»). Спим период: и счёт ядра обнуляется, и
        // процессор не греется кадрами, которых не видно. Этот поток — поток отрисовки (прямое соединение).
        {
            static std::chrono::steady_clock::time_point last;
            const auto now = std::chrono::steady_clock::now();
            if (now - last < std::chrono::milliseconds(3)) {
                const timespec nap{0, 8000000};
                nanosleep(&nap, nullptr);
                last = std::chrono::steady_clock::now();
            } else {
                last = now;
            }
        }
        // страховка сняла приоритет — вернуть его, но не сразу: через 10 с, с очередным кадром
        // (заодно заново ставится предел непрерывной работы: после сигнала ядро само отодвигает его на секунду)
        if (long long at = g_demotedAt.load(std::memory_order_relaxed)) {
            const long long now = std::chrono::steady_clock::now().time_since_epoch().count();
            if (std::chrono::steady_clock::duration(now - at) > std::chrono::seconds(10)
                && g_demotedAt.compare_exchange_strong(at, 0)) {
                g_again = true;
                g_asked = false;
            }
        }
        if (g_asked.exchange(true))
            return;
        const int tid = int(syscall(SYS_gettid));
        QMetaObject::invokeMethod(window, [window, tid] {
            if (ask(tid, g_again.load()))
                return;
            auto *back = new QDBusServiceWatcher(QStringLiteral("org.naomi.Phone"), QDBusConnection::systemBus(),
                                                 QDBusServiceWatcher::WatchForRegistration, window);
            QObject::connect(back, &QDBusServiceWatcher::serviceRegistered, window, [back, tid] {
                if (ask(tid, g_again.load()))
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
    QTimer::singleShot(1600, owner, boostDeskThreads);
    QTimer::singleShot(8100, owner, boostDeskThreads);
}

// Кадр стола на монитор проходит ещё через два потока оболочки, и у обоих было обычное место в очереди:
//  · поток службы трансляции (naomi-stream) принимает такты монитора, кормит кодер и отправляет сжатые кадры —
//    за 25 с работы он 8 с ждал процессор;
//  · поток видеодрайвера (…:gdrv0) исполняет команды отрисовки — главный поток (nice −10) стоит и ждёт его, а тот
//    ждёт процессор в общей очереди: кадр рисовался 10–13 мс вместо 3.
// Им — то же место, что главному потоку (nice −10): очередь, а не мощность (docs/DESKTOP.md, «Потоки кадра стола
// ждали процессор», 14 декабря 2026). Зовётся после старта и когда стол начинают смотреть: потоки рождаются не
// сразу, а право на −10 служба даёт чуть позже запуска. Обход /proc/self/task — два десятка коротких файлов.
void boostDeskThreads()
{
    if (qEnvironmentVariableIsSet("NAOMI_NO_MAIN_BOOST"))
        return;
    const QDir tasks(QStringLiteral("/proc/self/task"));
    for (const QString &name : tasks.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QFile comm(tasks.filePath(name) + "/comm");
        if (!comm.open(QIODevice::ReadOnly))
            continue;
        const QByteArray who = comm.readAll().trimmed();
        if (who != "naomi-stream" && !who.contains(":gdrv"))
            continue;
        const int tid = name.toInt();
        errno = 0;
        if (getpriority(PRIO_PROCESS, id_t(tid)) <= -10 && errno == 0)
            continue;
        if (setpriority(PRIO_PROCESS, id_t(tid), -10) != 0)
            continue;
        // Одного nice мало. Планировщик ядра (EEVDF) даёт работающему потоку доработать свою «долю» (~3–4 мс),
        // прежде чем пустит проснувшегося, каким бы важным тот ни был: запись ядра 14 декабря 2026 — поток
        // трансляции (nice −10) ждал 4,0 мс за потоком браузера (nice 0), пока тот раз в 5–10 с занимает все ядра
        // (docs/DESKTOP.md, «Поток кадра ждал за браузером»). Исключение у ядра одно: проснувшийся с долей
        // короче, чем у работающего, сменяет его сразу. Поэтому просим короткую долю — 0,3 мс. Это не «больше
        // процессора»: доля времени у потока та же, меняется только то, как скоро его пустят.
        // Только потоку трансляции. Потокам видеодрайвера и потоку интерфейса короткую долю давали тоже —
        // замен кадров на столе стало меньше, но прокрутка на экране телефона испортилась: 20–40 пропусков на
        // 5670 кадров вместо 2–11 (поток с короткой долей и вытесняют так же скоро, как пускают). Убрано в тот же
        // вечер; не возвращать, не перемерив `tools/phone bench прокрутка`.
        const bool shortSlice = who == "naomi-stream" && !qEnvironmentVariableIsSet("NAOMI_NO_SHORT_SLICE")
                                && setSlice(tid, -10, 300000);
        qInfo("naomi.boost: %s (поток %d) — кадр стола вне очереди (nice -10%s)", who.constData(), tid,
              shortSlice ? ", короткая доля" : "");
    }
}
