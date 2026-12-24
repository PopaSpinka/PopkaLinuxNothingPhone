// «Браузер» — Naomi Web с НаомиОС: отдельный процесс, движок Chromium из Qt WebEngine. Свою полосу вкладок
// не рисует: полосу и режим панели рисует стол оболочки, как bcdesk в НаомиОС (docs/WEB.md). Окружение задаёт
// оболочка (app_launcher): сокет Wayland, GPU через libhybris, масштаб стола 1,5.
#include "keyboard_context.h"
#include "spell.h"
#include "unix_signals.h"
#include "web_bridge.h"
#include "web_filter.h"
#include "web_store.h"

#include <QDBusMessage>
#include <QDBusConnection>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QLocale>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSettings>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSurfaceFormat>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QtPlugin>

#include <atomic>
#include <thread>

#include <sched.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

// модуль ввода «naomi» (QT_IM_MODULE ставит оболочка): клавиши зрителя стола приходят через него (D-Bus
// org.naomi.Input.p<pid>, keyboard_context.h) — любой раскладкой
Q_IMPORT_PLUGIN(KeyboardContextPlugin)

// Из <QtWebEngineQuick/qtwebenginequickglobal.h>. Заголовков WebEngine в среде сборки нет (пакета -dev не
// ставили), а из C++ нужна только эта функция: она экспортирована из libQt6WebEngineQuick.so.6 — той же
// сборки Qt 6.10.2, что в системе. Всё остальное — QML (модуль QtWebEngine).
namespace QtWebEngineQuick {
void initialize();
}

// Режим приложения: страница со ссылкой наружу (target=_blank) — браузеру стола новой вкладкой (оболочка:
// org.naomi.Web.Open, тот же путь, что у xdg-open Claude, docs/CLAUDE.md). Оболочки нет — ссылка не открывается.
class WebAppLinks : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;
    Q_INVOKABLE void openOutside(const QUrl &url)
    {
        if (url.scheme() != QLatin1String("http") && url.scheme() != QLatin1String("https"))
            return;
        QDBusMessage call = QDBusMessage::createMethodCall("org.naomi.Web", "/web", "org.naomi.Web", "Open");
        call << url.toString();
        QDBusConnection::sessionBus().call(call, QDBus::NoBlock);
    }
};

// Телефон: просьбы браузера к оболочке. Пока на странице идёт видео, сценарий страницы (Phone.qml, videoScript)
// раз в 10 с пишет в журнал страницы метку token; браузер в ответ зовёт keepScreenOn() — оболочка начинает отсчёт до
// гашения экрана заново (org.naomi.Shell, power.h). Метка случайная и живёт в отдельном мире сценариев: сайт её
// не видит и подделать не может. Браузер упал или видео встало — просьбы кончились, экран гаснет как обычно.
//
// Видео на весь экран (docs/WEB.md, «Видео на весь экран и поворот»): setFullscreen(true) — оболочке «окно на весь
// экран, без строки состояния» (org.naomi.Shell /apps); watchOrientation(true) — naomid включает датчик положения
// для браузера (Sensors.Watch: просьба — от имени браузера на шине, у оболочки своя), orientation — что он говорит:
// top-up, left-up, right-up, bottom-up, face-up, face-down, unknown. Выключили, браузер закрылся — датчик снова спит.
class PhoneHost : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString token MEMBER m_token CONSTANT)
    Q_PROPERTY(QString orientation READ orientation NOTIFY orientationChanged)
    // видео раскодирует видеоблок (hwVideoOn): YouTube можно VP9, нельзя только AV1 (scripts/youtube-noav1.js)
    Q_PROPERTY(bool hwVideo READ hwVideo CONSTANT)
public:
    using QObject::QObject;
    Q_INVOKABLE void keepScreenOn()
    {
        QDBusConnection::sessionBus().call(QDBusMessage::createMethodCall("org.naomi.Shell", "/power", "org.naomi.Shell.Power", "Activity"),
                                           QDBus::NoBlock);
    }

    Q_INVOKABLE void setFullscreen(bool on)
    {
        QDBusMessage m = QDBusMessage::createMethodCall("org.naomi.Shell", "/apps", "org.naomi.Shell.Apps", "Fullscreen");
        m << on;
        QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
    }

    QString orientation() const { return m_orientation; }
    bool hwVideo() const;
    Q_INVOKABLE void watchOrientation(bool on)
    {
        if (on == m_watching)
            return;
        m_watching = on;
        QDBusConnection bus = QDBusConnection::systemBus();
        if (on)
            bus.connect(kPhone, kSensors, "org.freedesktop.DBus.Properties", "PropertiesChanged", this,
                        SLOT(onSensors(QString, QVariantMap, QStringList)));
        else
            bus.disconnect(kPhone, kSensors, "org.freedesktop.DBus.Properties", "PropertiesChanged", this,
                           SLOT(onSensors(QString, QVariantMap, QStringList)));
        QDBusMessage watch = QDBusMessage::createMethodCall(kPhone, kSensors, "org.naomi.Phone.Sensors", "Watch");
        watch << (on ? QStringList{QStringLiteral("orientation")} : QStringList{});
        bus.call(watch, QDBus::NoBlock);
        if (!on) {
            setOrientation(QStringLiteral("unknown"));
            return;
        }
        // положение уже известно (датчик держит кто-то ещё) — сигнала о смене не будет: спросить
        QDBusMessage get = QDBusMessage::createMethodCall(kPhone, kSensors, "org.freedesktop.DBus.Properties", "Get");
        get << QStringLiteral("org.naomi.Phone.Sensors") << QStringLiteral("Orientation");
        auto *w = new QDBusPendingCallWatcher(bus.asyncCall(get), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
            const QDBusPendingReply<QDBusVariant> r = *w;
            w->deleteLater();
            if (m_watching && r.isValid())
                setOrientation(r.value().variant().toString());
        });
    }

    // «Загрузки» браузера: удалить файл. Только из папки загрузок — путь проверяется, ссылки наружу не считаются
    Q_INVOKABLE bool removeDownload(const QString &path)
    {
        const QString dir = QFileInfo(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)).canonicalFilePath();
        const QFileInfo file(path);
        if (dir.isEmpty() || !file.isFile() || file.isSymLink() || !file.canonicalFilePath().startsWith(dir + '/'))
            return false;
        return QFile::remove(file.canonicalFilePath());
    }

signals:
    void orientationChanged();

private slots:
    void onSensors(const QString &, const QVariantMap &changed, const QStringList &)
    {
        if (m_watching && changed.contains(QStringLiteral("Orientation")))
            setOrientation(changed.value(QStringLiteral("Orientation")).toString());
    }

private:
    void setOrientation(const QString &o)
    {
        if (o == m_orientation)
            return;
        m_orientation = o;
        emit orientationChanged();
    }

    static constexpr const char *kPhone = "org.naomi.Phone";
    static constexpr const char *kSensors = "/org/naomi/Phone/Sensors";
    const QString m_token = "naomi-video-" + QUuid::createUuid().toString(QUuid::Id128);
    QString m_orientation = QStringLiteral("unknown");
    bool m_watching = false;
};

// Видео — видеоблоком телефона (docs/WEB.md, «Аппаратное видео в движке»), пока NAOMI_WEB_HWVIDEO не «0»
static bool hwVideoOn()
{
    return qgetenv("NAOMI_WEB_HWVIDEO") != "0";
}

bool PhoneHost::hwVideo() const
{
    return hwVideoOn();
}

// язык оболочки («Система» → «Язык», ~/.config/naomi/look.ini): ru | en
static QString shellLang()
{
    const QSettings look(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/naomi/look.ini",
                         QSettings::IniFormat);
    return look.value("look/lang", "ru").toString() == QLatin1String("en") ? QStringLiteral("en") : QStringLiteral("ru");
}

// Палитра окон, что рисует сам Qt WebEngine поверх страницы: alert / confirm / prompt сайта, вход на сайт, подсказка,
// выбор файла и цвета (QtWebEngine/ControlsDelegates: Qt Quick Controls и SystemPalette). Они были светлыми и
// выделялись на тёмном столе; здесь — цвета темы (Naomi.Ui Theme, DeskStyle): окно — surface, поле — уголь новой
// вкладки, выделение — янтарь .35. Стиль Controls — Fusion: «Basic» по умолчанию держит свою светлую палитру, и
// текст из этой (SystemPalette) выходил светлым по светлому (docs/WEB.md, «Тёмные сайты и полоса „Нить“»)
static QPalette darkPalette()
{
    const QColor bg("#0e0f0c"), surface("#161614"), raised("#1b1b18"), text("#ece9e3"), dim("#7d786e"),
        amber("#d8b25a");
    QPalette p;
    p.setColor(QPalette::Window, surface);
    p.setColor(QPalette::WindowText, text);
    p.setColor(QPalette::Base, bg);
    p.setColor(QPalette::AlternateBase, raised);
    p.setColor(QPalette::Text, text);
    p.setColor(QPalette::PlaceholderText, dim);
    p.setColor(QPalette::Button, raised);
    p.setColor(QPalette::ButtonText, text);
    p.setColor(QPalette::BrightText, amber);
    p.setColor(QPalette::Light, QColor("#2e2c27"));
    p.setColor(QPalette::Midlight, QColor("#24231f"));
    p.setColor(QPalette::Mid, QColor("#2e2c27"));
    p.setColor(QPalette::Dark, QColor("#0a0a08"));
    p.setColor(QPalette::Shadow, Qt::black);
    p.setColor(QPalette::Highlight, QColor(216, 178, 90, 89));   // янтарь .35 — как выделение в строке адреса
    p.setColor(QPalette::HighlightedText, text);
    p.setColor(QPalette::Accent, amber);
    p.setColor(QPalette::Link, amber);
    p.setColor(QPalette::LinkVisited, amber);
    p.setColor(QPalette::ToolTipBase, surface);
    p.setColor(QPalette::ToolTipText, text);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, dim);
    return p;
}

// «Потокам кадров — без очереди» (docs/SMOOTH.md, раздел 12). У оболочки поток, отдающий кадры экрану, идёт вне
// очереди процессора (shell/app/thread_boost.h); у браузера все потоки были равны, и три потока, через которые
// проходит каждый кадр страницы, ждали процессор за фоновой работой движка (замер: по 4–6 мс). Поднимаем их до
// nice −8 — так же, как сам Chromium делает на Android и ChromeOS. Право на это даёт служба naomid оболочке, а
// программы наследуют; права нет — setpriority отказывает, всё остаётся как было. Потоки страниц живут в дочерних
// процессах и появляются с каждой вкладкой, поэтому обход повторяется.
static void boostFrameThreads()
{
    static const QByteArrayList wanted{"QSGRenderThread", "VizCompositorTh", "Chrome_InProcGp", "Compositor"};
    const QByteArray self = QByteArray::number(getpid());
    // Главный поток принимает касания и передаёт их странице: ему то же место в очереди, иначе свой же поток
    // видеочипа (nice −8) его оттеснял — касание опаздывало к кадру (docs/SMOOTH.md, раздел 14).
    // SCHED_RESET_ON_FORK: потоки и процессы, которые он запустит, приоритет не наследуют
    if (getpriority(PRIO_PROCESS, id_t(getpid())) > -8) {
        sched_param none{};
        syscall(SYS_sched_setscheduler, getpid(), SCHED_OTHER | SCHED_RESET_ON_FORK, &none);
        setpriority(PRIO_PROCESS, id_t(getpid()), -8);
    }
    const QStringList procs = QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &proc : procs) {
        bool isPid = false;
        proc.toInt(&isPid);
        if (!isPid)
            continue;
        if (proc.toLatin1() != self) {   // не мы — тогда только наш прямой потомок (процесс страницы движка)
            QFile stat(QStringLiteral("/proc/%1/stat").arg(proc));
            if (!stat.open(QIODevice::ReadOnly))
                continue;
            const QByteArray line = stat.readAll();
            const QByteArrayList rest = line.mid(line.lastIndexOf(')') + 2).split(' ');   // состояние, родитель, …
            if (rest.size() < 2 || rest[1] != self)
                continue;
        }
        const QString tasks = QStringLiteral("/proc/%1/task").arg(proc);
        for (const QString &task : QDir(tasks).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QFile comm(tasks + '/' + task + QStringLiteral("/comm"));
            if (!comm.open(QIODevice::ReadOnly) || !wanted.contains(comm.readAll().trimmed()))
                continue;
            const id_t tid = task.toUInt();
            if (getpriority(PRIO_PROCESS, tid) > -8)
                setpriority(PRIO_PROCESS, tid, -8);
        }
    }
}

// Потоки кадров — без очереди (boostFrameThreads), через 1,5 с после запуска и раз в 5 с: новые процессы страниц.
// Обход списка процессов — в отдельном потоке: в главном он раз в 5 с останавливал касания и кадры на 20–40 мс
// (запись под рукой владельца, docs/SMOOTH.md, раздел 16)
static void startBoost(QGuiApplication &app)
{
    if (qEnvironmentVariableIsSet("NAOMI_WEB_NO_BOOST"))
        return;
    static std::atomic_flag busy = ATOMIC_FLAG_INIT;
    const auto inBackground = [] {
        if (busy.test_and_set())
            return;
        std::thread([] { boostFrameThreads(); busy.clear(); }).detach();
    };
    QTimer::singleShot(1500, &app, inBackground);
    auto *again = new QTimer(&app);
    QObject::connect(again, &QTimer::timeout, &app, inBackground);
    again->start(5000);
}

// Режим приложения: naomi-web --app АДРЕС --name ИМЯ — одна страница во всё окно, без вкладок и связи со столом,
// свой профиль (~/.local/share/naomi/webapp/ИМЯ): веб-программа своим окном. Вход, клавиши, масштаб — как у браузера.
static int runApp(QGuiApplication &app, const QString &url, const QString &name)
{
    app.setApplicationName("naomi-webapp");
    app.setDesktopFileName(name);
    const QString data = QDir::homePath() + "/.local/share/naomi/webapp/" + name;
    const QString cache = QDir::homePath() + "/.cache/naomi/webapp/" + name;
    QDir().mkpath(data);
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    QDir().mkpath(downloads);
    KeyboardContext::setRealKeys(true);
    QQmlApplicationEngine engine;
    engine.addImportPath(app.applicationDirPath() + "/../../qml");   // Naomi.Ui: крутилка ожидания
    WebAppLinks links;
    QQmlContext *ctx = engine.rootContext();
    ctx->setContextProperty("appUrl", QUrl(url));
    ctx->setContextProperty("appName", name);
    ctx->setContextProperty("appDataDir", data);
    ctx->setContextProperty("appCacheDir", cache);
    ctx->setContextProperty("webDownloadDir", downloads);
    ctx->setContextProperty("appLinks", &links);
    QObject::connect(&engine, &QQmlEngine::quit, &app, &QGuiApplication::quit);
    engine.load(QUrl::fromLocalFile(app.applicationDirPath() + "/qml/App.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *unixSignals = new UnixSignals(&app);
    QObject::connect(unixSignals, &UnixSignals::terminate, &app, &QGuiApplication::quit);
    // окно свернули — страница на паузе (App.qml: скрыта и Frozen), развернули — дальше (naomiApps.pause, как у игр)
    QObject *root = engine.rootObjects().constFirst();
    QObject::connect(unixSignals, &UnixSignals::pauseRequested, root, [root] { root->setProperty("paused", true); });
    QObject::connect(unixSignals, &UnixSignals::screenshot, root, [root] { root->setProperty("paused", false); });
    return app.exec();
}

// Телефон (docs/WEB.md, «На телефоне»): браузер — программа оболочки телефона (ShellView: external "web"), свой
// экран Phone.qml — страница и нижняя полоса, клавиатура в окне (KeyboardPanel). Профиль — тот же, что у браузера
// стола: ~/.local/share/naomi/web
static int runPhone(QGuiApplication &app)
{
    app.setApplicationName("naomi-web");
    app.setDesktopFileName("naomi-web");
    qputenv("QT_QUICK_CONTROLS_STYLE", "Fusion");   // окна сайтов (alert, вход) — по тёмной палитре
    QGuiApplication::setPalette(darkPalette());
    const QString data = QDir::homePath() + "/.local/share/naomi/web";
    const QString cache = QDir::homePath() + "/.cache/naomi/web";
    QDir().mkpath(data);
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    QDir().mkpath(downloads);
    WebFilter filter(data + "/filters.txt", QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                                                + "/naomi/web-shield.ini");
    Spell spell;
    PhoneHost host;
    QQmlApplicationEngine engine;
    engine.addImportPath(app.applicationDirPath() + "/../../qml");   // Naomi.Ui: тема, язык, клавиатура
    QQmlContext *ctx = engine.rootContext();
    ctx->setContextProperty("webHost", &host);
    ctx->setContextProperty("webScripts", QUrl::fromLocalFile(app.applicationDirPath() + "/scripts").toString());
    ctx->setContextProperty("webDataDir", data);
    ctx->setContextProperty("webCacheDir", cache);
    ctx->setContextProperty("webDownloadDir", downloads);
    ctx->setContextProperty("webFilter", &filter);
    ctx->setContextProperty("webTall", qEnvironmentVariableIntValue("NAOMI_WEB_TALL"));   // проба «контейнер»
    ctx->setContextProperty("naomiKeyboard", KeyboardContext::instance());
    ctx->setContextProperty("naomiSpell", &spell);
    QObject::connect(&engine, &QQmlEngine::quit, &app, &QGuiApplication::quit);
    engine.load(QUrl::fromLocalFile(app.applicationDirPath() + "/qml/Phone.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *unixSignals = new UnixSignals(&app);
    QObject::connect(unixSignals, &UnixSignals::terminate, &app, &QGuiApplication::quit);
    startBoost(app);
    return app.exec();
}


int main(int argc, char **argv)
{
    // телефон: оболочка телефона запускает без метки стола (NAOMI_DESK_APP ставит только стол, app_launcher).
    // Сайтам — мобильная страница по ширине окна (<meta viewport>) и касания (Chromium на Linux их иначе не ждёт)
    const bool phone = qEnvironmentVariableIsEmpty("NAOMI_DESK_APP");
    // Язык — как у оболочки: без --lang движок брал «en» (у службы оболочки нет LANG), и сайты, страницы ошибок и
    // свои окна движка были английскими при русской оболочке (3 декабря 2026). Что сайтам слать в запросах —
    // Phone.qml, httpAcceptLanguage. Смена языка оболочки действует с нового запуска браузера
    if (phone) {
        // Такт кадров движка — по настоящей частоте экрана, которую намерила оболочка (NAOMI_REFRESH_HZ; у этого
        // экрана около 119,75 Гц, а не 120), и без подстройки фазы: подстройка скачками сама давала рывки при броске
        // страницы (docs/SMOOTH.md, раздел 8; правка движка — device/webengine/0001-display-pacing.patch)
        bool hzOk = false;
        const double hz = qgetenv("NAOMI_REFRESH_HZ").toDouble(&hzOk);
        if (hzOk && hz > 10 && hz < 1000 && qEnvironmentVariableIsEmpty("QTWEBENGINE_VSYNC")) {
            qputenv("QTWEBENGINE_VSYNC", "rate");
            qputenv("QTWEBENGINE_VSYNC_HZ", QByteArray::number(hz, 'f', 4));
        }
        // Свой движок второй версии (выпуск 105) ведёт такт по настоящим моментам обновления экрана, которые
        // оболочка пишет в файл (shell/kmsflip/kmsflip.c), а время касаний берёт как есть — от ядра
        // (shell/app/shell_touch.h). Движок без этой правки переменные не читает — остаётся частота выше
        const QByteArray vsyncFile = qgetenv("XDG_RUNTIME_DIR") + "/naomi-vsync";
        if (QFile::exists(QString::fromLocal8Bit(vsyncFile)) && qEnvironmentVariableIsEmpty("QTWEBENGINE_VSYNC_FILE"))
            qputenv("QTWEBENGINE_VSYNC_FILE", vsyncFile);
        // Сдвиг такта от обновления экрана, мкс: подобран «глазом» 3 декабря 2026 (docs/SMOOTH.md, раздел 8) —
        // при 4000 кадр браузера успевает к оболочке; при 0–2000 и 7000 рывков под пальцем втрое больше
        if (qEnvironmentVariableIsEmpty("QTWEBENGINE_VSYNC_OFFSET_US"))
            qputenv("QTWEBENGINE_VSYNC_OFFSET_US", "4000");
        // Очередь готовых кадров между движком и окном (правка движка 0002, выпуск 107): окно берёт по одному кадру
        // за свой, кадры не заменяют друг друга. Вместе с тактом оболочки (shell/app/beat_gate.h) — 3–5 % рывков
        // после броска вместо 7–10 % (docs/SMOOTH.md, раздел 11). Цена — прокрутка на кадр (8 мс) позже.
        // Вернуть как было: QTWEBENGINE_SWAP_ACK=off в окружении
        if (qEnvironmentVariableIsEmpty("QTWEBENGINE_SWAP_ACK"))
            qputenv("QTWEBENGINE_SWAP_ACK", "queue");
        // Уменьшенные копии новых картинок строит видеочип, а не процессор (правка движка 0004, выпуск 110;
        // docs/SMOOTH.md, раздел 14): иначе поток, выдающий кадры, вставал на 10–28 мс на каждой въезжающей
        // картинке. Вернуть как было: QTWEBENGINE_MIPS=cpu в окружении
        if (qEnvironmentVariableIsEmpty("QTWEBENGINE_MIPS"))
            qputenv("QTWEBENGINE_MIPS", "gpu");
        if (qEnvironmentVariableIsEmpty("QTWEBENGINE_TOUCH_MONOTONIC"))
            qputenv("QTWEBENGINE_TOUCH_MONOTONIC", "1");
        const bool ru = shellLang() == QLatin1String("ru");
        QLocale::setDefault(QLocale(ru ? QStringLiteral("ru_RU") : QStringLiteral("en_US")));
        // Видеоблок телефона (docs/WEB.md, «Аппаратное видео в движке»): видео раскодирует он, а не процессор —
        // движок с правкой 0006 (выпуск 113 и новее); старый движок признаки не знает и молча их пропускает.
        // Выключить — NAOMI_WEB_HWVIDEO=0 в окружении: всё раскодирует процессор, как раньше
        const QByteArray hwVideo = hwVideoOn() ? ",AcceleratedVideoDecoder,AcceleratedVideoEncoder" : "";
        if (qEnvironmentVariableIsEmpty("QTWEBENGINE_CHROMIUM_FLAGS"))
            qputenv("QTWEBENGINE_CHROMIUM_FLAGS", QByteArray("--enable-viewport --touch-events=enabled "
                                                             "--enable-features=OverlayScrollbar") + hwVideo + QByteArray(" "
                                                             // сайтам: указатель — палец, наведения нет (pointer: coarse,
                                                             // hover: none); иначе движок на Linux отвечает «мышь»
                                                             "--blink-settings=primaryPointerType=2,availablePointerTypes=2,"
                                                             "primaryHoverType=1,availableHoverTypes=1,"
                                                             // оболочка тёмная — сайтам «тёмная тема»
                                                             // (prefers-color-scheme: dark): у кого она есть, включат
                                                             "preferredColorScheme=0 --lang=")
                                                      + (ru ? "ru" : "en-US"));
    }
#ifdef NAOMI_DESK_IRIS
    if (!phone && hwVideoOn() && qEnvironmentVariableIsEmpty("QTWEBENGINE_CHROMIUM_FLAGS"))
        qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--enable-features=AcceleratedVideoDecoder,AcceleratedVideoEncoder");
#endif
    // Режим разработчика (docs/DIAG.md): порт отладки движка — только пока есть метка в памяти; ставит и
    // стирает её tools/phone webtrace. Порт слушает один телефон (127.0.0.1); после перезагрузки метки нет
    if (QFile::exists(QString::fromLocal8Bit(qgetenv("XDG_RUNTIME_DIR") + "/naomi-webdebug"))
        && qEnvironmentVariableIsEmpty("QTWEBENGINE_REMOTE_DEBUGGING"))
        qputenv("QTWEBENGINE_REMOTE_DEBUGGING", "127.0.0.1:9222");
    // до QGuiApplication: общий контекст GL движку и окну
    QtWebEngineQuick::initialize();
    // Qt в Ubuntu собран под настольный OpenGL, а GPU телефона (Android EGL) умеет только OpenGL ES.
    // Формат — после initialize(): она ставит свой, и без ES окно не создаёт поверхность EGL.
    // На телефоне (Nura, Mesa) — формат по умолчанию: с OpenGL ES 3.0 силой Qt не создавал контекст и браузер падал
    // («QRhiGles2: Failed to create context», 2 декабря 2026)
#ifndef NAOMI_DESK_IRIS
    if (!phone) {
        QSurfaceFormat format = QSurfaceFormat::defaultFormat();
        format.setRenderableType(QSurfaceFormat::OpenGLES);
        format.setVersion(3, 0);
        QSurfaceFormat::setDefaultFormat(format);
    }

#endif
    QGuiApplication app(argc, argv);
    QGuiApplication::setFont(QFont(QStringLiteral("Google Sans")));
    const QStringList args = app.arguments();
    const int appArg = args.indexOf("--app");
    if (appArg > 0 && appArg + 1 < args.size()) {
        const int nameArg = args.indexOf("--name");
        const QString name = nameArg > 0 && nameArg + 1 < args.size() ? args[nameArg + 1] : QStringLiteral("app");
        return runApp(app, args[appArg + 1], name);
    }
    if (phone)
        return runPhone(app);
    app.setApplicationName("naomi-web");
    qputenv("QT_QUICK_CONTROLS_STYLE", "Fusion");   // окна сайтов — по палитре darkPalette() (Main.qml)
    QGuiApplication::setPalette(darkPalette());
    app.setDesktopFileName("naomi-web");   // app_id окна: по нему стол узнаёт браузер

    // профиль: вход на сайтах, история, закладки — ~/.local/share/naomi/web; кэш — ~/.cache/naomi/web
    const QString data = QDir::homePath() + "/.local/share/naomi/web";
    const QString cache = QDir::homePath() + "/.cache/naomi/web";
    QDir().mkpath(data);
    const QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    QDir().mkpath(downloads);

    KeyboardContext::setRealKeys(true);   // сайтам — нажатия клавиш (keyboard_context.h)
    // реклама и слежка — мимо (web_filter.h); раньше движка QML: профиль страниц держит его до конца
    WebFilter filter(data + "/filters.txt", QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                                                + "/naomi/web-shield.ini");
    QQmlApplicationEngine engine;
    WebStore store(data, &engine);   // «Избранное», история, значки, сеанс
    WebBridge bridge;                // связь со столом
    QQmlContext *ctx = engine.rootContext();
    ctx->setContextProperty("webDataDir", data);
    ctx->setContextProperty("webCacheDir", cache);
    ctx->setContextProperty("webDownloadDir", downloads);
    ctx->setContextProperty("webNewtab", QUrl::fromLocalFile(app.applicationDirPath() + "/newtab/newtab.html"));
    ctx->setContextProperty("webScripts", QUrl::fromLocalFile(app.applicationDirPath() + "/scripts").toString());
    ctx->setContextProperty("webStore", &store);
#ifdef NAOMI_DESK_IRIS
    ctx->setContextProperty("deskHwVideo", hwVideoOn());
#else
    ctx->setContextProperty("deskHwVideo", false);
#endif
    ctx->setContextProperty("webBridge", &bridge);
    ctx->setContextProperty("webFilter", &filter);
    QObject::connect(&engine, &QQmlEngine::quit, &app, &QGuiApplication::quit);
    engine.load(QUrl::fromLocalFile(app.applicationDirPath() + "/qml/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    // оболочка закрывает программу SIGTERM: выйти мягко — движок допишет куки и историю
    auto *unixSignals = new UnixSignals(&app);
    QObject::connect(unixSignals, &UnixSignals::terminate, &app, &QGuiApplication::quit);
    return app.exec();
}

#include "main.moc"
