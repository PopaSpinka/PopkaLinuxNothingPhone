#include <cerrno>
#include <cstring>
#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "perf.h"

#include "gpu.h"

#include <QDBusConnectionInterface>
#include <QDir>
#include <QFile>
#include <QLoggingCategory>

#include <cerrno>
#include <cstring>
#include <sys/resource.h>

Q_LOGGING_CATEGORY(lcPerf, "naomid.perf")

namespace {

// Пол частоты по группам ядер SM7250 (кГц): малые A55 (policy0), большое A76 (policy6), главное A76 (policy7) —
// ступени из scaling_available_frequencies, около 3/4 наибольшей. Замер 17 ноября 2026 (docs/DESKTOP.md)
const struct { const char *policy; const char *floor; } kFloors[] = {
    {"policy0", "1363200"}, {"policy6", "1478400"}, {"policy7", "1766400"}};
const char kCpufreq[] = "/sys/devices/system/cpu/cpufreq/";
// «Экран плавно» — пол частоты по группам ядер SM7325 (Nothing Phone 1), кГц: малые A55 (policy0, до 1804800),
// большие A78 (policy4, до 2400000), главное A78 (policy7, до 2515200); ступени из scaling_available_frequencies
const struct { const char *policy; const char *floor; } kSmoothFloors[] = {
    {"policy0", "1324800"}, {"policy4", "1228800"}, {"policy7", "1324800"}};
// группа планировщика оболочки: schedtune подключает shell-prepare (/dev/stune)
const char kStune[] = "/dev/stune";
const char kShellGroup[] = "/dev/stune/shell";
const char kShellBoost[] = "20";
const int kShellNice = -5;   // поток интерфейса оболочки в режиме стола (boostShell)
// Приложение Android на переднем плане (группа top-app — её держит сам Android в контейнере Waydroid; программ
// телефона в ней нет): подъём — как у Pixel 5 в покое (10), будить на свободном ядре, на больших ядрах — как у Android
// при касании (/vendor/etc/powerhint.json: TASchedtuneBoost 30/10, TASchedtuneHighCap 1/0). Подсказок касаний
// Android в контейнере никто не шлёт, и игра без этого жила на малых ядрах (docs/ANDROID.md, «Скорость»)
const char kAppGroup[] = "/dev/stune/top-app";
const char kAppBoost[] = "10";
// Защита «корпус» для процессора (зона skin-therm-cpu: 37, 39, 41, 43 °C — ступени наибольшей частоты ядер) в режиме
// стола — на 4 °C позже: 41, 43, 45, 47 (выбор пользователя 17 ноября 2026: телефон лежит на столе, а не в руке).
// offset зоны прибавляется к её показанию (так же сдвигает пороги Android — powerhint.json, SkinThermCpuTzOffset).
// Зону skin-therm (ток зарядки с 36 °C, ядра и видеочип на 45 и 47 °C) и плату sdm-therm не трогаем
const char kSkinCpuOffset[] = "/sys/devices/virtual/thermal/tz-by-name/skin-therm-cpu/offset";
const char kSkinCpuShift[] = "-4000";
// Сон ядер в режиме стола — только самый мелкий (C0, выход 60 мкс): запрос PM QoS — число мкс в открытом файле,
// действует, пока файл открыт (служба упала — ядро снимает само). Глубокий сон (C1, C2) у SM7250 — выход 0,9 мс на
// малых ядрах и 1,2–1,9 мс на больших, а кадр стола — цепочка коротких пробуждений раз в 13–17 мс (прерывание кабеля →
// sshd → поток трансляции → поток интерфейса → видеочип → кодер → сеть): между ними ядра успевали уснуть, и каждое
// звено ждало, пока ядро проснётся. Рентген 19 ноября 2026 (docs/XRAY.md): поток трансляции 82 % времени не работал,
// а ждал ядро (ожидание после пробуждения 0,7/1,3 мс, медиана/95 %), поток интерфейса — 1,0 мс на каждое пробуждение.
// Замер (tools/deskbench, по два прогона): от такта до распакованного на приставке 26,9 → 24,1 мс, такт до потока
// интерфейса (95 %) 4,0 → 1,1–1,7 мс, опорный кадр 47 → 42 мс; цена в покое +0,05–0,12 Вт (1,08 → 1,14–1,19)
const char kCpuLatency[] = "/dev/cpu_dma_latency";
const qint32 kCpuLatencyUs = 100;

bool write(const QString &path, const QByteArray &value)
{
    QFile f(path);
    if (f.open(QIODevice::WriteOnly) && f.write(value) == value.size())
        return true;
    qCWarning(lcPerf, "%s ← %s: %s", qPrintable(path), value.constData(), qPrintable(f.errorString()));
    return false;
}

QByteArray read(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
}

} // namespace

Perf::Perf(Gpu *gpu, QObject *parent)
    : BusObject("/org/naomi/Phone/Perf", "org.naomi.Phone.Perf", parent)
    , m_gpu(gpu)
{
    set("Desk", false);
    set("Smooth", false);
    set("Awake", false);
    m_watch.setConnection(bus());
    m_watch.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&m_watch, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &who) {
        m_watch.removeWatchedService(who);
        if (m_holders.remove(who)) {
            qCInfo(lcPerf, "стол на полную: %s ушёл с шины — отпускаю", qPrintable(who));
            apply();
        }
        if (m_awakeHolders.remove(who)) {
            set("Awake", !m_awakeHolders.isEmpty());
            awake(desk() || !m_awakeHolders.isEmpty());
        }
        if (m_smoothHolders.remove(who)) {
            qCInfo(lcPerf, "экран плавно: %s ушёл с шины — отпускаю", qPrintable(who));
            applySmooth();
        }
    });
    // Память под буферы видеочипа ядро выдаёт крупными блоками (до 2 МБ), а не страницами по 4 КБ
    // (docs/SMOOTH.md, раздел 15). Буферы — это общая память ядра (shmem); по страничке ядро набирало буфер
    // нового куска страницы браузера 15–50 мс, и всё это время стоял готовый кадр. Мощности не добавляет.
    // «within_size» — крупный блок только там, где он целиком помещается в буфер. Выключить: пустой файл
    // /etc/naomi/no-big-pages (тогда значение не трогаем), вернуть сразу — записать «never» в тот же файл ядра
    const QString bigPages = QStringLiteral("/sys/kernel/mm/transparent_hugepage/shmem_enabled");
    if (QFile::exists(bigPages) && !QFile::exists(QStringLiteral("/etc/naomi/no-big-pages"))) {
        if (write(bigPages, "within_size"))
            qCInfo(lcPerf, "память видеочипа: крупными блоками (shmem_enabled=within_size)");
    }
    floors(false);   // служба могла упасть, держа
    skin(false);
    boostApps(false);
    if (QFile::exists(QLatin1String(kShellGroup)))
        boostShell(false);
}

void Perf::HoldDesk(bool on)
{
    if (!calledFromDBus())
        return;
    const QString who = message().service();
    if (on) {
        m_holders.insert(who);
        if (!m_watch.watchedServices().contains(who))
            m_watch.addWatchedService(who);
        m_shellPid = bus().interface()->servicePid(who).value();
    } else {
        m_holders.remove(who);
        if (!m_smoothHolders.contains(who) && !m_awakeHolders.contains(who))
            m_watch.removeWatchedService(who);
    }
    apply();
}

void Perf::HoldSmooth(bool on)
{
    if (!calledFromDBus())
        return;
    const QString who = message().service();
    if (on) {
        // Оболочке и программам, которые она запустит (предел наследуется), — право поднимать своим потокам место
        // в очереди процессора до nice −10 (docs/SMOOTH.md, раздел 12). Без него все потоки браузера равны: поток,
        // отдающий кадры, ждал процессор по 4–6 мс за фоновой отрисовкой. Мощности это не добавляет — только
        // очередь; выше −10 и приоритета реального времени этим не получить
        const uint pid = bus().interface()->servicePid(who).value();
        const rlimit nice{30, 30};   // предел 30 — это nice до 20 − 30 = −10
        if (pid && prlimit(pid_t(pid), RLIMIT_NICE, &nice, nullptr) != 0)
            qCWarning(lcPerf, "право на приоритет потоков процессу %u: %s", pid, strerror(errno));
        m_smoothHolders.insert(who);
        if (!m_watch.watchedServices().contains(who))
            m_watch.addWatchedService(who);
    } else {
        m_smoothHolders.remove(who);
        if (!m_holders.contains(who) && !m_awakeHolders.contains(who))
            m_watch.removeWatchedService(who);
    }
    applySmooth();
}

void Perf::HoldAwake(bool on)
{
    if (!calledFromDBus())
        return;
    const QString who = message().service();
    if (on) {
        m_awakeHolders.insert(who);
        if (!m_watch.watchedServices().contains(who))
            m_watch.addWatchedService(who);
    } else {
        m_awakeHolders.remove(who);
        if (!m_holders.contains(who) && !m_smoothHolders.contains(who))
            m_watch.removeWatchedService(who);
    }
    set("Awake", !m_awakeHolders.isEmpty());   // в журнал не пишем: меняется на каждое движение
    awake(desk() || !m_awakeHolders.isEmpty());
}

bool Perf::RealtimeThread(int tid)
{
    if (!calledFromDBus() || tid <= 0)
        return false;
    const uint pid = bus().interface()->servicePid(message().service()).value();
    if (!pid || !QFile::exists(QStringLiteral("/proc/%1/task/%2").arg(pid).arg(tid))) {
        qCWarning(lcPerf, "приоритет потоку %d: это не поток зовущего (процесс %u)", tid, pid);
        return false;
    }
    rlimit limit{};
    if (prlimit(pid_t(pid), RLIMIT_RTTIME, nullptr, &limit) != 0 || limit.rlim_max > 200000) {
        qCWarning(lcPerf, "приоритет потоку %d: процесс %u не ограничил себе непрерывную работу", tid, pid);
        return false;
    }
    sched_param param{};
    param.sched_priority = 5;
    // прямой вызов ядра: sched_setscheduler в библиотеке musl — заглушка («не реализовано»)
    if (syscall(SYS_sched_setscheduler, tid, SCHED_FIFO | SCHED_RESET_ON_FORK, &param) != 0) {
        qCWarning(lcPerf, "приоритет потоку %d: %s", tid, strerror(errno));
        return false;
    }
    qCInfo(lcPerf, "поток %d процесса %u — кадр экрану вне очереди", tid, pid);
    return true;
}

void Perf::applySmooth()
{
    const bool on = !m_smoothHolders.isEmpty();
    if (on == smooth())
        return;
    for (const auto &f : kSmoothFloors) {
        const QString dir = QLatin1String(kCpufreq) + QLatin1String(f.policy);
        if (!QDir(dir).exists())
            continue;
        const QByteArray value = on ? QByteArray(f.floor) : read(dir + "/cpuinfo_min_freq");
        if (!value.isEmpty())
            write(dir + "/scaling_min_freq", value);
    }
    m_gpu->holdSmooth(on);
    set("Smooth", on);
    qCInfo(lcPerf, "экран плавно: %s", on ? "да — пол частот ядер, видеочип не ниже 450 МГц" : "нет — частоты свои");
}

void Perf::apply()
{
    const bool on = !m_holders.isEmpty();
    if (on == desk())
        return;
    floors(on);
    awake(on || !m_awakeHolders.isEmpty());
    boostShell(on);
    boostApps(on);
    m_gpu->holdTop(on);
    skin(on);
    set("Desk", on);
    qCInfo(lcPerf, "стол на полную: %s", on ? "да — пол частот ядер, ядра без глубокого сна, оболочка и Android "
                                                 "подняты, видеочип 625 МГц, пороги корпуса +4 °C"
                                            : "нет — частоты, сон ядер, видеочип и пороги корпуса свои");
}

void Perf::floors(bool on)
{
    for (const auto &f : kFloors) {
        const QString dir = QLatin1String(kCpufreq) + QLatin1String(f.policy);
        if (!QDir(dir).exists())
            continue;
        const QByteArray value = on ? QByteArray(f.floor) : read(dir + "/cpuinfo_min_freq");
        if (!value.isEmpty())
            write(dir + "/scaling_min_freq", value);
    }
}

void Perf::awake(bool on)
{
    if (!on) {
        m_cpuLatency.close();
        return;
    }
    if (m_cpuLatency.isOpen())
        return;
    m_cpuLatency.setFileName(QLatin1String(kCpuLatency));
    if (!m_cpuLatency.open(QIODevice::WriteOnly | QIODevice::Unbuffered)
        || m_cpuLatency.write(reinterpret_cast<const char *>(&kCpuLatencyUs), sizeof kCpuLatencyUs) != sizeof kCpuLatencyUs) {
        qCWarning(lcPerf, "%s: %s — ядра спят как обычно", kCpuLatency, qPrintable(m_cpuLatency.errorString()));
        m_cpuLatency.close();
    }
}

void Perf::boostShell(bool on)
{
    const QString group = QLatin1String(kShellGroup);
    if (on) {
        if (!QFile::exists(QLatin1String(kStune) + "/schedtune.boost")) {
            qCWarning(lcPerf, "schedtune не подключён (%s) — оболочка без подъёма", kStune);
            return;
        }
        QDir().mkpath(group);
        if (m_shellPid)
            write(group + "/cgroup.procs", QByteArray::number(m_shellPid));
    } else if (!QFile::exists(group)) {
        return;
    }
    // prefer_idle — будить на свободном ядре, а не ставить в очередь к занятому; prefer_high_cap — из свободных брать
    // большие: без него поток интерфейса стола полжизни шёл на малых A55 (свободных больше) — шаг растягивания окна
    // 9 мс на ядре 0 против 3 на ядре 7, кадр стола (95 %) вдвое дольше (прогон стола 19 ноября 2026: долгих событий
    // на малых ядрах 162 → 1, docs/DESKTOP.md, «Прогон стола»). Без режима — как у всех
    write(group + "/schedtune.prefer_idle", on ? "1" : "0");
    write(group + "/schedtune.prefer_high_cap", on ? "1" : "0");
    write(group + "/schedtune.boost", on ? kShellBoost : "0");
    // Поток интерфейса оболочки (главный: его tid — pid процесса) — вперёд программ стола: на больших ядрах с ним
    // Chromium (браузер листают — оба больших ядра заняты), и такт ждал своей очереди до 15 мс (прогон стола
    // 19 ноября 2026: «в очереди за ядром»). Остальные потоки оболочки — как были
    if (m_shellPid && setpriority(PRIO_PROCESS, id_t(m_shellPid), on ? kShellNice : 0) != 0)
        qCWarning(lcPerf, "приоритет потока интерфейса оболочки (%u): %s", m_shellPid, strerror(errno));
}

// Группу top-app создаёт init Android при включении контейнера (mkdir, chown — значений не пишет), а режим стола
// включается раньше — после загрузки телефона группы ещё нет. Поэтому служба создаёт её сама: mkdir Android тогда
// ничего не меняет, подъём остаётся (проверено 18 ноября 2026 после перезагрузки)
void Perf::boostApps(bool on)
{
    const QString group = QLatin1String(kAppGroup);
    if (!QFile::exists(QLatin1String(kStune) + "/schedtune.boost"))
        return;
    if (on)
        QDir().mkpath(group);
    else if (!QFile::exists(group))
        return;
    write(group + "/schedtune.prefer_idle", on ? "1" : "0");
    write(group + "/schedtune.prefer_high_cap", on ? "1" : "0");
    write(group + "/schedtune.boost", on ? kAppBoost : "0");
}

void Perf::skin(bool on)
{
    if (QFile::exists(QLatin1String(kSkinCpuOffset)))
        write(QLatin1String(kSkinCpuOffset), on ? kSkinCpuShift : "0");
}
