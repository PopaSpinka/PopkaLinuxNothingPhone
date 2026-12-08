#include "update.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QLoggingCategory>
#include <QProcess>
#include <QSettings>

Q_LOGGING_CATEGORY(lcUpdate, "naomid.update")

namespace {
const char DIR[] = "/var/lib/naomi/update";
const char SCRIPT[] = "/usr/local/lib/naomi/naomi-update";
const char STORE[] = "/var/lib/naomi/state/update.conf";
const qint64 kDay = 24 * 3600;

QList<QStringList> table(const QString &file)
{
    QList<QStringList> rows;
    QFile f(QLatin1String(DIR) + "/" + file);
    if (!f.open(QIODevice::ReadOnly))
        return rows;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).remove('\n');
        if (!line.isEmpty())
            rows << line.split('\t');
    }
    return rows;
}
}

Update::Update(QObject *parent)
    : BusObject("/org/naomi/Phone/Update", "org.naomi.Phone.Update", parent)
{
    QDir().mkpath(DIR);
    set("AutoCheck", QSettings(QLatin1String(STORE), QSettings::IniFormat).value("autoCheck", true).toBool());
    load();
    // скрипт заменяет файлы целиком (новый файл поверх старого) — следим за папкой
    m_watch.addPath(DIR);
    m_reload.setSingleShot(true);
    m_reload.setInterval(150);
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, &m_reload, qOverload<>(&QTimer::start));
    connect(&m_reload, &QTimer::timeout, this, &Update::load);
    m_auto.setInterval(3600 * 1000);
    connect(&m_auto, &QTimer::timeout, this, &Update::autoTick);
    m_auto.start();
    if (state() == "reboot")   // телефон перезагрузили после возврата — пометку снимает скрипт
        QProcess::startDetached(SCRIPT, {"settle"});
    QTimer::singleShot(10 * 60 * 1000, this, &Update::autoTick);   // после загрузки — когда сеть уже поднялась
}

void Update::load()
{
    QHash<QString, QString> kv;
    QFile f(QLatin1String(DIR) + "/state");
    if (f.open(QIODevice::ReadOnly))
        while (!f.atEnd()) {
            const QString line = QString::fromUtf8(f.readLine()).remove('\n');
            const int eq = line.indexOf('=');
            if (eq > 0)
                kv[line.left(eq)] = line.mid(eq + 1);
        }
    set("State", kv.value("state", "idle"));
    set("Phase", kv.value("phase"));
    set("Done", kv.value("done").toInt());
    set("Total", kv.value("total").toInt());
    set("Count", kv.value("count").toInt());
    set("Important", kv.value("important").toInt());
    set("Checked", kv.value("checked").toLongLong());
    set("LastUpdate", kv.value("last_update").toLongLong());
    set("Error", kv.value("error"));
    set("Result", kv.value("result"));
    set("ResultAt", kv.value("result_at").toLongLong());
    set("KernelVersion", kv.value("kernel_ver"));
    // до первой проверки файла нет — не пугаем словом «нет правки»: смотрим сами
    set("KernelOurs", kv.contains("kernel_ours")
                          ? kv.value("kernel_ours") == "1"
                          : !QDir("/sys/bus/auxiliary/devices").entryList({"pmic_glink.power-supply.*"}).isEmpty());
    set("KernelPinned", kv.value("kernel_pinned", "1") == "1");
    set("KernelNew", kv.value("kernel_new"));
    set("QtNew", kv.value("qt_new"));
    set("RollbackAt", kv.value("rollback_at").toLongLong());

    QVariantList packages;
    for (const QStringList &r : table("packages")) {
        if (r.size() < 6)
            continue;
        packages << QVariantMap{{"name", r[0]}, {"from", r[1]}, {"to", r[2]}, {"origin", r[3]},
                                {"important", r[4].contains("imp")}, {"pre", r[4].contains("pre")}, {"action", r[5]}};
    }
    set("Packages", packages);
    QVariantList news;
    for (const QStringList &r : table("news"))
        if (r.size() >= 2)
            news << QVariantMap{{"date", r[0]}, {"title", r[1]}, {"fresh", r.value(2) == "new"}};
    set("News", news);
}

// скрипт — своей временной службой: переживает перезапуск naomid; второй запуск, пока идёт первый, systemd не даст
void Update::run(const QStringList &args)
{
    const QString st = state();
    if (st == "checking" || st == "installing") {
        qCInfo(lcUpdate, "обновление уже занято (%s) — просьба «%s» пропущена", qPrintable(st), qPrintable(args.join(' ')));
        return;
    }
    qCInfo(lcUpdate, "naomi-update %s", qPrintable(args.join(' ')));
    QProcess::startDetached("systemd-run",
                            QStringList{"--unit=naomi-update", "--collect", "--quiet", "--description=Обновление системы",
                                        SCRIPT} + args);
}

void Update::Check() { run({"check"}); }
void Update::Install() { run({"install"}); }
void Update::Rollback() { run({"rollback"}); }

void Update::SetAutoCheck(bool on)
{
    QSettings(QLatin1String(STORE), QSettings::IniFormat).setValue("autoCheck", on);
    set("AutoCheck", on);
}

void Update::autoTick()
{
    if (!autoCheck() || state() != "idle")
        return;
    if (QDateTime::currentSecsSinceEpoch() - checked() >= kDay)
        run({"check", "quiet"});
}
