#include <QQuickImageProvider>
// Оболочка Nura на eglfs_kms с отдельной сценой рабочего стола.
#include "android_move.h"
#include "android_surface.h"
#include "web_surface.h"
#include "force_quit.h"
#include "desk_probe.h"
#include "desk_shot.h"
#include "desktop_screen.h"
#include "game_library.h"
#include "pad_keys.h"
#include "sound_equalizer.h"
#include "system_monitor.h"
#include "files_model.h"
#include "files_service.h"
#include "preview_service.h"
#include "preview_video.h"
#include "video_plane.h"
#include "stream_service.h"
#include "term_link.h"
#include "term_view.h"
#include "web_link.h"
#include "app_launcher.h"
#include "beat_gate.h"
#include "camera_device.h"
#include "code_pin.h"
#include "dev_screenshot.h"
#include "dev_trace.h"
#include "display_stats.h"
#include "gallery_store.h"
#include "video_player.h"
#include "keyboard_context.h"
#include "mainline_stubs.h"
#include "phone_client.h"
#include "power.h"
#include "project_file.h"
#include "wallpaper_store.h"
#include "motion_hold.h"
#include "gc_gate.h"
#include "shell_compositor.h"
#include "thread_boost.h"
#include "web_settings.h"
#include "spell.h"
#include "system_stats.h"
#include "unix_signals.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDBusServiceWatcher>
#include <QFont>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QScreen>
#include <QWaylandCompositor>
#include <QWaylandViewporter>
#include <QtPlugin>

#include <memory>
#include <wayland-server-core.h>

#ifdef NAOMI_WEB_INSIDE
#include "web_filter.h"
#include <QDir>
#include <QStandardPaths>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#endif

Q_IMPORT_PLUGIN(KeyboardContextPlugin)

int main(int argc, char **argv)
{
    qputenv("QT_IM_MODULE", "naomi");   // своя клавиатура (keyboard_context); программам не передаётся
    // калибровки камер (device/camera/, docs/CAMERA.md): наша папка — первой, дальше обычные места libcamera
    if (!qEnvironmentVariableIsSet("LIBCAMERA_IPA_CONFIG_PATH"))
        qputenv("LIBCAMERA_IPA_CONFIG_PATH", qgetenv("HOME") + "/.local/share/naomi/camera:/etc/libcamera/ipa:/usr/share/libcamera/ipa");
    qunsetenv("LD_PRELOAD");   // прослойка kmsflip — только оболочке, не программам, которые она запускает
#ifdef NAOMI_WEB_INSIDE
    // Проба «страница внутри оболочки» (docs/SMOOTH.md, раздел 10): те же настройки движка, что у браузера
    // (apps/web/main.cpp), и общий контекст GL — до QGuiApplication
    const QString webInside = qEnvironmentVariable("NAOMI_WEB_INSIDE");
    if (!webInside.isEmpty()) {
        if (qEnvironmentVariableIsEmpty("QTWEBENGINE_VSYNC")) {
            qputenv("QTWEBENGINE_VSYNC", "rate");
            qputenv("QTWEBENGINE_VSYNC_HZ", qEnvironmentVariable("NAOMI_REFRESH_HZ", "119.75").toLatin1());
        }
        if (qEnvironmentVariableIsEmpty("QTWEBENGINE_VSYNC_FILE"))
            qputenv("QTWEBENGINE_VSYNC_FILE", qgetenv("XDG_RUNTIME_DIR") + "/naomi-vsync");
        if (qEnvironmentVariableIsEmpty("QTWEBENGINE_VSYNC_OFFSET_US"))
            qputenv("QTWEBENGINE_VSYNC_OFFSET_US", "4000");
        if (qEnvironmentVariableIsEmpty("QTWEBENGINE_TOUCH_MONOTONIC"))
            qputenv("QTWEBENGINE_TOUCH_MONOTONIC", "1");
        if (qEnvironmentVariableIsEmpty("QTWEBENGINE_CHROMIUM_FLAGS"))
            qputenv("QTWEBENGINE_CHROMIUM_FLAGS", "--enable-viewport --touch-events=enabled --enable-features=OverlayScrollbar "
                                                  "--blink-settings=primaryPointerType=2,availablePointerTypes=2,"
                                                  "primaryHoverType=1,availableHoverTypes=1,preferredColorScheme=0 --lang=ru");
        QtWebEngineQuick::initialize();
    }
#endif
    ProbedApp app(argc, argv);   // долгие события потока интерфейса — в трассу стола (desk_probe.h)
    app.setApplicationName("naomi-shell");
    pinCodeStart();
    QGuiApplication::setFont(QFont(QStringLiteral("Google Sans")));

    const QString waylandSocket = "wayland-naomi";
    const double density = app.primaryScreen()->devicePixelRatio();

    DisplayStats stats;
    PhoneClient phone;
    SystemStats system;
    Power power;
    if (!QDBusConnection::sessionBus().registerObject(QStringLiteral("/power"), &power,
                                                      QDBusConnection::ExportScriptableSlots)
        || !QDBusConnection::sessionBus().registerService(QStringLiteral("org.naomi.Shell")))
        qWarning("naomi: org.naomi.Shell на сессионной шине не занять — видео в браузере не удержит экран");
    AppLauncher apps(waylandSocket, density);
    if (!QDBusConnection::sessionBus().registerObject(QStringLiteral("/apps"), &apps, QDBusConnection::ExportScriptableSlots))
        qWarning("naomi: /apps на сессионной шине не занять — видео браузера не встанет на весь экран");
    apps.setRefreshSource([&stats] { return stats.measuredHz(); });
    AndroidStub android;
    ProjectFile project;
    WallpaperStore wallpaper;
    GalleryStore gallery;
    CameraDevice camera;
    WebSettings web;
    qmlRegisterType<CameraView>("Naomi.Shell", 1, 0, "CameraView");
    qmlRegisterType<VideoView>("Naomi.Shell", 1, 0, "VideoView");
    StreamService stream;
    FilesService files;
    PreviewService preview;
    WebLink deskWeb;
    TermLink term;
    GameLibrary games;
    PadKeys padKeys(&games);
    ForceQuit force(&apps, &term);
    qmlRegisterType<FilesModel>("Naomi.Files", 1, 0, "FilesModel");
    qmlRegisterType<VideoPlane>("Naomi.Preview", 1, 0, "VideoPlane");
    qmlRegisterUncreatableType<PreviewVideo>("Naomi.Preview", 1, 0, "PreviewVideo", QStringLiteral("naomiPreview.video"));
    qmlRegisterType<SoundEqualizer>("Naomi.Desk", 1, 0, "SoundEqualizer");   // эквалайзер окна звука стола
    qmlRegisterType<MonitorGraph>("Naomi.Desk", 1, 0, "MonitorGraph");       // график монитора системы
    qmlRegisterType<AndroidMove>("Naomi.Desk", 1, 0, "AndroidMove");         // окно Android тащит стол
    qmlRegisterType<AndroidSurface>("Naomi.Desk", 1, 0, "AndroidSurface");   // поверхность окна Android
    qmlRegisterType<WebSurface>("Naomi.Desk", 1, 0, "WebSurface");           // страница браузера по контуру окна
    qmlRegisterType<TermView>("Naomi.Desk", 1, 0, "TermView");               // текст вкладки «Терминала»
    qmlRegisterType<ShellCompositor>("Naomi.Shell", 1, 0, "ShellCompositor");
    std::unique_ptr<DevTrace> trace(qEnvironmentVariableIsSet("NAOMI_TRACE") ? new DevTrace : nullptr);
    auto onScreen = [&] {
        stats.setActive(power.displayOn());
        phone.setActive(power.displayOn() || stream.connected(), power.dozing());
        power.setDesk(stream.desktop());
    };
    // «Экран плавно» (naomid Perf, docs/SMOOTH.md): пока экран горит — пол частот ядер и видеочипа, иначе кадр не
    // успевает к обновлению панели 120 Гц. naomid перезапустился (у нового режима нет) — просим заново
    // И пока стол движется (идут такты монитора, и ещё 3 с): без пола частоты ядер гуляют, кадр стола идёт то за
    // 16, то за 19 мс, и приёмник не может поставить такт — кадры попадают то в одно обновление монитора, то в
    // соседнее (14 декабря 2026, docs/DESKTOP.md, «Ровные 75 кадров»). В покое стола пола нет
    auto holdSmooth = [&power, &stream] {
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.naomi.Phone"),
                                                        QStringLiteral("/org/naomi/Phone/Perf"),
                                                        QStringLiteral("org.naomi.Phone.Perf"),
                                                        QStringLiteral("HoldSmooth"));
        m << (power.displayOn() || stream.deskMoving());
        QDBusConnection::systemBus().asyncCall(m);
    };
    static QDBusServiceWatcher phoneBack(QStringLiteral("org.naomi.Phone"), QDBusConnection::systemBus(),
                                         QDBusServiceWatcher::WatchForRegistration);
    QObject::connect(&phoneBack, &QDBusServiceWatcher::serviceRegistered, &app, holdSmooth);
    QObject::connect(&power, &Power::displayOnChanged, &app, holdSmooth);
    QObject::connect(&stream, &StreamService::deskMovingChanged, &app, holdSmooth);
    // стол начали смотреть — потоки кадра стола уже есть: им место в очереди, как главному (thread_boost.h)
    const auto deskThreads = [&stream] {
        static bool was = false;
        if (stream.desktop() && !was)
            QTimer::singleShot(2000, &stream, boostDeskThreads);
        was = stream.desktop();
    };
    QObject::connect(&stream, &StreamService::changed, &app, deskThreads);
    // стол мог начаться раньше, чем мы подписались (служба трансляции поднимается первой)
    QTimer::singleShot(3000, &app, deskThreads);
    holdSmooth();
    QObject::connect(&stream, &StreamService::changed, &app, onScreen);
    QObject::connect(&power, &Power::displayOnChanged, &app, onScreen);
    QObject::connect(&power, &Power::dozingChanged, &app, onScreen);

    Spell spell;
    QQmlApplicationEngine engine;
    phone.setEngine(&engine);
    engine.addImportPath(app.applicationDirPath() + "/../qml");
    QQmlContext *ctx = engine.rootContext();
    ctx->setContextProperty("naomiDisplay", &stats);
    ctx->setContextProperty("naomiPower", &power);
    ctx->setContextProperty("naomiPhone", &phone);
    ctx->setContextProperty("naomiSystem", &system);
    ctx->setContextProperty("naomiApps", &apps);
    ctx->setContextProperty("naomiAndroid", &android);
    ctx->setContextProperty("naomiProject", &project);
    ctx->setContextProperty("naomiWallpaper", &wallpaper);
    ctx->setContextProperty("naomiGallery", &gallery);
    ctx->setContextProperty("naomiCamera", &camera);
    ctx->setContextProperty("naomiWeb", &web);
    ctx->setContextProperty("deskWeb", &deskWeb);
    ctx->setContextProperty("naomiFiles", &files);
    ctx->setContextProperty("naomiPreview", &preview);
    ctx->setContextProperty("naomiGames", &games);
    ctx->setContextProperty("naomiPadKeys", &padKeys);
    ctx->setContextProperty("naomiTerm", &term);
    ctx->setContextProperty("naomiForce", &force);
    QObject::connect(&stream, &StreamService::viewerWallpaper, &files, &FilesService::setWallpaper);
    engine.addImageProvider(QStringLiteral("gallery"), GalleryStore::thumbProvider());   // плитки галереи
    ctx->setContextProperty("naomiKeyboard", KeyboardContext::instance());
    ctx->setContextProperty("naomiSpell", &spell);
    ctx->setContextProperty("naomiStream", &stream);
    ctx->setContextProperty("naomiDensity", density);
    ctx->setContextProperty("naomiWaylandSocket", waylandSocket);
    ctx->setContextProperty("naomiTrace", trace.get());
#ifdef NAOMI_WEB_INSIDE
    const QString webData = QDir::homePath() + "/.local/share/naomi/web";
    WebFilter webFilter(webData + "/filters.txt", QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                                                      + "/naomi/web-shield.ini");
    ctx->setContextProperty("naomiWebInside", webInside);
    ctx->setContextProperty("webFilter", &webFilter);
    ctx->setContextProperty("webDataDir", webData);
    ctx->setContextProperty("webCacheDir", QDir::homePath() + "/.cache/naomi/web");
#else
    ctx->setContextProperty("naomiWebInside", QString());
#endif
    QObject::connect(&engine, &QQmlEngine::quit, &app, &QGuiApplication::quit);

    const QString qml = qEnvironmentVariable("NAOMI_QML", app.applicationDirPath() + "/qml/Main.qml");
    engine.load(QUrl::fromLocalFile(qml));
    QQuickWindow *window = nullptr;
    for (QWindow *w : app.topLevelWindows())
        if ((window = qobject_cast<QQuickWindow *>(w)))
            break;
    if (!window)
        return 1;
    auto *compositor = qobject_cast<QWaylandCompositor *>(engine.rootObjects().value(0));
    apps.setCompositor(compositor);
    if (compositor) {
        (new QWaylandViewporter(compositor))->initialize();
        // касания — программам в самом начале кадра (как в main.cpp)
        QObject::connect(window, &QQuickWindow::beforeSynchronizing, compositor, [compositor] {
            wl_display_flush_clients(compositor->display());
        }, Qt::DirectConnection);
    }

    power.attach(window);
    force.setCompositor(compositor);
    SystemMonitor monitor;   // монитор системы — окно под индикатором подключения; живёт дольше сцены стола
    DesktopScreen desktop(&engine, app.applicationDirPath() + "/qml/desktop/Desktop.qml", QSize(1600, 900), 1.6);
    ctx->setContextProperty("naomiDesk", &desktop);   // масштаб стола — программам стола (Desktop.qml)
    monitor.setDesk(&desktop);
    ctx->setContextProperty("naomiMonitor", &monitor);
    // скриншоты стола (Shift+Alt+3 и 4, docs/DESKTOP.md, «Скриншоты»): миниатюра — image://deskshot/N
    auto *shot = new DeskShot(&desktop, &app);   // живёт дольше сцены стола (её корень удаляет ~DesktopScreen)
    engine.addImageProvider(QStringLiteral("deskshot"), shot->imageProvider());
    ctx->setContextProperty("naomiShot", shot);
    new DeskProbe(&desktop, &deskWeb, &app);   // зонд стола для замеров по SSH (desk_probe.h): трасса кадров, выборки стека
    desktop.setPhoneWindow(window);
    if (compositor)
        desktop.setCompositor(compositor);
    stream.attachDesktop(&desktop);
    stream.attach(window);
    QObject::connect(&stream, &StreamService::activity, &power, &Power::activity);
    auto syncDeskViewer = [&] {
        deskWeb.setDesk(stream.enabled(), stream.connected());
        apps.setDeskBoost(stream.connected() && stream.desktop());
    };
    QObject::connect(&stream, &StreamService::changed, &deskWeb, syncDeskViewer);
    QObject::connect(&deskWeb, &WebLink::freezeDesk, &apps, &AppLauncher::freezeDesk);
    syncDeskViewer();
    stats.watch(compositor);
    MotionHold motion;
    if (!qEnvironmentVariableIsSet("NAOMI_NO_MOTION_HOLD"))
        motion.attach(window);   // ядра не засыпают, пока идут кадры (motion_hold.h)
    GcGate gcGate(&engine);   // уборка памяти JS — не во время движения (gc_gate.h)
    gcGate.attach(window);
    BeatGate beat;
    if (!qEnvironmentVariableIsSet("NAOMI_NO_BEAT"))
        beat.attach(window, compositor);   // кадр оболочки — по такту экрана, поток интерфейса не ждёт (beat_gate.h)
    if (!qEnvironmentVariableIsSet("NAOMI_NO_BOOST"))
        boostDisplayThreads(window);   // кадр экрану — вне очереди (thread_boost.h)
        boostMainThread(window);       // касания программе — вне очереди
    stats.attach(window);   // счёт кадров по окну: своего драйвера экрана здесь нет (frame_meter.h)
    if (trace)
        trace->attach(window);
    auto *unixSignals = new UnixSignals(&app);
    QObject::connect(unixSignals, &UnixSignals::terminate, &apps, &AppLauncher::closeAll);
    QObject::connect(&apps, &AppLauncher::allClosed, &app, &QGuiApplication::quit);
    QObject::connect(unixSignals, &UnixSignals::screenshot, window, [window] { takeScreenshot(window); });
    bool restart = false;
    QObject::connect(&stats, &DisplayStats::restartRequested, &apps, [&] {
        restart = true;
        apps.closeAll();
    });
    const int code = app.exec();
    return restart ? kRestartExitCode : code;
}
