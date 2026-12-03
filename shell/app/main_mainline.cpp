// Оболочка под mainline Linux (Nothing Phone 1, Nura): та же оболочка телефона, что в main.cpp, без частей,
// завязанных на Android: рабочий стол с трансляцией, Android-приложения, «Просмотр», «Файлы», «Терминал», игры.
// Экран — штатный eglfs_kms из Qt (KMS + Mesa), не свой eglfs_naomi. Что и когда возвращается — docs/PORT.md.
// main.cpp оставлен как образец полной сборки: под mainline он не собирается.
#include "app_launcher.h"
#include "camera_device.h"
#include "code_pin.h"
#include "dev_screenshot.h"
#include "dev_trace.h"
#include "display_stats.h"
#include "gallery_store.h"
#include "keyboard_context.h"
#include "mainline_stubs.h"
#include "phone_client.h"
#include "power.h"
#include "project_file.h"
#include "wallpaper_store.h"
#include "shell_compositor.h"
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

Q_IMPORT_PLUGIN(KeyboardContextPlugin)

int main(int argc, char **argv)
{
    qputenv("QT_IM_MODULE", "naomi");   // своя клавиатура (keyboard_context); программам не передаётся
    // калибровки камер (device/camera/, docs/CAMERA.md): наша папка — первой, дальше обычные места libcamera
    if (!qEnvironmentVariableIsSet("LIBCAMERA_IPA_CONFIG_PATH"))
        qputenv("LIBCAMERA_IPA_CONFIG_PATH", qgetenv("HOME") + "/.local/share/naomi/camera:/etc/libcamera/ipa:/usr/share/libcamera/ipa");
    QGuiApplication app(argc, argv);
    app.setApplicationName("naomi-shell");
    pinCodeStart();
    QGuiApplication::setFont(QFont(QStringLiteral("Google Sans")));

    const QString waylandSocket = "wayland-naomi";
    const double density = app.primaryScreen()->devicePixelRatio();

    DisplayStats stats;
    PhoneClient phone;
    SystemStats system;
    Power power;
    AppLauncher apps(waylandSocket, density);
    AndroidStub android;
    ProjectFile project;
    WallpaperStore wallpaper;
    GalleryStore gallery;
    CameraDevice camera;
    qmlRegisterType<CameraView>("Naomi.Shell", 1, 0, "CameraView");
    StreamStub stream;
    qmlRegisterType<ShellCompositor>("Naomi.Shell", 1, 0, "ShellCompositor");
    std::unique_ptr<DevTrace> trace(qEnvironmentVariableIsSet("NAOMI_TRACE") ? new DevTrace : nullptr);
    auto onScreen = [&] {
        stats.setActive(power.displayOn());
        phone.setActive(power.displayOn(), power.dozing());
    };
    // «Экран плавно» (naomid Perf, docs/SMOOTH.md): пока экран горит — пол частот ядер и видеочипа, иначе кадр не
    // успевает к обновлению панели 120 Гц. naomid перезапустился (у нового режима нет) — просим заново
    auto holdSmooth = [&power] {
        QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.naomi.Phone"),
                                                        QStringLiteral("/org/naomi/Phone/Perf"),
                                                        QStringLiteral("org.naomi.Phone.Perf"),
                                                        QStringLiteral("HoldSmooth"));
        m << power.displayOn();
        QDBusConnection::systemBus().asyncCall(m);
    };
    static QDBusServiceWatcher phoneBack(QStringLiteral("org.naomi.Phone"), QDBusConnection::systemBus(),
                                         QDBusServiceWatcher::WatchForRegistration);
    QObject::connect(&phoneBack, &QDBusServiceWatcher::serviceRegistered, &app, holdSmooth);
    QObject::connect(&power, &Power::displayOnChanged, &app, holdSmooth);
    holdSmooth();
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
    engine.addImageProvider(QStringLiteral("gallery"), GalleryStore::thumbProvider());   // плитки галереи
    ctx->setContextProperty("naomiKeyboard", KeyboardContext::instance());
    ctx->setContextProperty("naomiSpell", &spell);
    ctx->setContextProperty("naomiStream", &stream);
    ctx->setContextProperty("naomiDensity", density);
    ctx->setContextProperty("naomiWaylandSocket", waylandSocket);
    ctx->setContextProperty("naomiTrace", trace.get());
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
