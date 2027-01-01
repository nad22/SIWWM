#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QProcess>
#include <QQmlContext>
#include <QUrl>
#include <QDir>
#include <QStandardPaths>
#include <QCursor>
#include <QDebug>
#include <QWindow>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>
#include <QLocalServer>
#include <QLocalSocket>
#include <locale.h>
#include <csignal>

#include "AppCore.h"
#include "modules/local_files/LocalFilesBackend.h"
#include "modules/plex/PlexBackend.h"
#include "modules/jellyfin/JellyfinBackend.h"
#include "modules/emby/EmbyBackend.h"
#include "modules/ambient_mode/AmbientModeBackend.h"
#include "modules/tv/TvBackend.h"
#include "modules/youtube/YouTubeBackend.h"
#include "modules/weather/WeatherBackend.h"
#include "modules/scripts/ScriptsBackend.h"
#include "player/MpvController.h"
#include "input/InputManager.h"
#include "input/IdleTracker.h"
#include "hardware/VcrHardwareController.h"
#include "update/UpdateManager.h"
#include "util/ExecPath.h"
#include "util/ZaparooLibrary.h"
#include "util/DisplayHandoff.h"
#ifdef Q_OS_MAC
#include "util/MacosUtils.h"
#endif

static QString resolveAppRoot() {
    QString envRoot = qEnvironmentVariable("APP_ROOT");
    if (!envRoot.isEmpty())
        return QDir(envRoot).canonicalPath();

    QString appDir = QCoreApplication::applicationDirPath();

    if (QCoreApplication::applicationFilePath().contains(".app/Contents/MacOS/"))
        return QDir(appDir + "/../Resources").canonicalPath();

    QDir fhsData(appDir + "/../share/240mp");
    if (fhsData.exists())
        return fhsData.canonicalPath();

    return QDir(appDir + "/..").canonicalPath();
}

static QString resolveDataRoot() {
    QString envRoot = qEnvironmentVariable("DATA_ROOT");
    if (!envRoot.isEmpty())
        return QDir(envRoot).canonicalPath();

    QString path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(path);
    return path;
}

// Terminating signals must unwind normally rather than killing the process where
// it stands. Without this, `systemctl stop`, `pkill`, or a shutdown can leave mpv
// or another process running and with the scripts module (takeover specifically), it
// could also leave a headless Pi on a blank VT with DRM master dropped, because
// ~DisplayHandoff never got the chance to put the display back.
//
// Async-signal-safe: only sets a flag. A 100 ms timer in main() polls it and calls
// quit() from the event loop, where destructors run properly.
static volatile std::sig_atomic_t g_termRequested = 0;
extern "C" void mp240HandleTerm(int) { g_termRequested = 1; }

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName("SIWWM");
    app.setApplicationVersion(QStringLiteral(APP_VERSION));

    std::signal(SIGTERM, mp240HandleTerm);
    std::signal(SIGINT,  mp240HandleTerm);
    std::signal(SIGHUP,  mp240HandleTerm);

    const QStringList appArgs = app.arguments();

    if (appArgs.contains(QStringLiteral("--stop-media"))) {
        QLocalSocket probe;
        probe.connectToServer(QStringLiteral("siwwm-zaparoo"));
        if (probe.waitForConnected(500)) {
            probe.write("STOP");
            probe.waitForBytesWritten(500);
            probe.disconnectFromServer();
        }
        return 0;
    }

    for (int i = 0; i + 1 < appArgs.size(); ++i) {
        if (appArgs.at(i) == QStringLiteral("--play-media")) {
            QLocalSocket probe;
            probe.connectToServer(QStringLiteral("siwwm-zaparoo"));
            if (probe.waitForConnected(500)) {
                qInfo("[Zaparoo] forwarding media path to running SIWWM: %s",
                      qPrintable(appArgs.at(i + 1)));
                probe.write(appArgs.at(i + 1).toUtf8());
                probe.waitForBytesWritten(500);

                QTimer termPoll;
                termPoll.setInterval(100);
                QObject::connect(&termPoll, &QTimer::timeout, [&]() {
                    if (g_termRequested) {
                        probe.write("STOP");
                        probe.waitForBytesWritten(500);
                        app.quit();
                    }
                });
                termPoll.start();
                return app.exec();
            }
            qWarning("[Zaparoo] no running SIWWM instance accepted --play-media; refusing second hardware instance");
            return 2;
        }
    }

    // Hide cursor — 240-MP is keyboard/gamepad-only so the cursor serves no
    // purpose. Hidden on all of Linux: headless EGLFS and desktop compositors
    // (Steam Deck / RPi desktop) alike, since the app runs fullscreen kiosk-style.
#ifdef Q_OS_LINUX
    QGuiApplication::setOverrideCursor(Qt::BlankCursor);
#endif
#ifdef Q_OS_MAC
    QGuiApplication::setOverrideCursor(Qt::BlankCursor);
    hideMacOSMenuBar();
#endif

    setlocale(LC_NUMERIC, "C");

    std::signal(SIGTERM, mp240HandleTerm);
    std::signal(SIGINT,  mp240HandleTerm);
    std::signal(SIGHUP,  mp240HandleTerm);
    QTimer termPoll;
    termPoll.setInterval(100);
    QObject::connect(&termPoll, &QTimer::timeout, &app, [&app]() {
        if (g_termRequested) {
            qInfo("[main] Termination signal received — shutting down cleanly");
            app.quit();
        }
    });
    termPoll.start();

    // Once, before anything looks for or spawns mpv / yt-dlp: the locators are
    // pure queries and deliberately do not touch the environment themselves.
    execpath::primeSystemPath();

    const QString appRoot  = resolveAppRoot();
    const QString dataRoot = resolveDataRoot();
    qDebug("[main] appRoot  = %s", qPrintable(appRoot));
    qDebug("[main] dataRoot = %s", qPrintable(dataRoot));

    // Log every attached display so a user can discover which index is their
    // target (e.g. a CRT) and set the app-level "display_index" in config.json
    // accordingly. Name is the localized display name on macOS, the RandR
    // output name on X11, the wl_output name on Wayland, and the single DRM
    // output on EGLFS.
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (int i = 0; i < screens.size(); ++i) {
        const QRect g = screens.at(i)->geometry();
        qInfo("[main] display index %d: \"%s\" %dx%d at (%d,%d)",
              i, qPrintable(screens.at(i)->name()),
              g.width(), g.height(), g.x(), g.y());
    }

    QQmlApplicationEngine engine;

    AppCore             appCore(appRoot, dataRoot);

    // Migration after removal of the 4:3 UI switch: an older install may still
    // contain ui_aspect=4:3 and a 640x480 config.txt entry. Restore the normal
    // HDMI mode once, persist 16:9, and leave the reboot to the user.
    if (appCore.get_setting(QString(), "ui_aspect").toString().compare("4:3", Qt::CaseInsensitive) == 0) {
        appCore.applyDisplayMode(QStringLiteral("16:9"));
        appCore.save_setting(QString(), "ui_aspect", QStringLiteral("16:9"));
    }

    // Which physical display the UI launches on. App-level "display_index"
    // (0 = primary screen, the previous hardcoded behaviour). Lets the UI open
    // on a secondary display without making it the OS primary. Applied on
    // macOS and desktop Linux (xcb/wayland); on single-display platforms
    // (Pi EGLFS, Steam Deck gaming mode under gamescope) the clamp below
    // resolves to 0 and everything stays a no-op.
    // On macOS, Qt's screen list and AppKit's NSScreen.screens share ordering,
    // so this index is valid for both the QML geometry below and the native
    // forceWindowFullScreenOnScreen() call after load.
    int displayIndex = appCore.get_setting(QString(), "display_index").toInt();
    if (displayIndex < 0 || displayIndex >= screens.size()) {
        if (displayIndex != 0)
            qWarning("[main] display_index %d is out of range (%lld displays attached) — falling back to display 0",
                     displayIndex, (long long)screens.size());
        displayIndex = 0;
    }
    QScreen *targetScreen = screens.value(displayIndex, QGuiApplication::primaryScreen());
    const QRect screenGeo = targetScreen ? targetScreen->geometry() : QRect(0, 0, 1920, 1080);
    qInfo("[main] UI target display index %d -> %dx%d at (%d,%d)",
          displayIndex, screenGeo.width(), screenGeo.height(), screenGeo.x(), screenGeo.y());

    LocalFilesBackend   localFiles(appRoot, dataRoot);
    PlexBackend         plexBackend(appRoot, dataRoot);
    JellyfinBackend     jellyfinBackend(appRoot, dataRoot);
    EmbyBackend         embyBackend(appRoot, dataRoot);
    AmbientModeBackend  ambientMode(dataRoot);
    TvBackend           tvBackend(appRoot, dataRoot);
    YouTubeBackend      youtubeBackend(appRoot, dataRoot);
    WeatherBackend      weatherBackend(appRoot, dataRoot);
    DisplayHandoff      displayHandoff;
    ScriptsBackend      scriptsBackend(appRoot, dataRoot, &displayHandoff);
    MpvController       mpvController(appRoot, dataRoot, &appCore, &displayHandoff);
    InputManager        inputManager(dataRoot, &appCore);
    VcrHardwareController vcrHardware(appRoot, dataRoot);

    QLocalServer zaparooServer;
    zaparooServer.removeServer(QStringLiteral("siwwm-zaparoo"));
    if (zaparooServer.listen(QStringLiteral("siwwm-zaparoo"))) {
        QObject::connect(&zaparooServer, &QLocalServer::newConnection, [&]() {
            QLocalSocket *socket = zaparooServer.nextPendingConnection();
            QObject::connect(socket, &QLocalSocket::readyRead, socket, [&, socket]() {
                const QString path = QString::fromUtf8(socket->readAll()).trimmed();
                if (path == "STOP") {
                    qInfo("[vcr.servo] NFC stop handoff: servo state unchanged");
                    mpvController.stop();
                    appCore.emitZaparooMediaRequested(QStringLiteral("STOP"));
                } else if (!path.isEmpty()) {
                    qInfo("[vcr.servo] NFC play handoff: servo state unchanged");
                    appCore.emitZaparooMediaRequested(path);
                }
            });
            QObject::connect(socket, &QLocalSocket::disconnected, socket, &QLocalSocket::deleteLater);
        });
    } else {
        qWarning("[Zaparoo] Could not create media handoff socket: %s",
                 qPrintable(zaparooServer.errorString()));
    }
    ZaparooLibrary      zaparooLibrary(dataRoot, &appCore, [&mpvController] { return mpvController.playbackActive(); });
    IdleTracker         idleTracker(60);   // disabled until Main.qml applies the saved setting
    UpdateManager       updateManager(appRoot, dataRoot);
    QObject::connect(&idleTracker, &IdleTracker::activityDetected,
                     &vcrHardware, &VcrHardwareController::recordActivity);

    // Playback follows the UI's display: mpv gets a --fs-screen* arg derived
    // from this on macOS / desktop Linux (no-op at index 0 and on headless).
    mpvController.setTargetDisplay(displayIndex, targetScreen ? targetScreen->name() : QString());

    // When the Qt window is inactive (fullscreen mpv has OS focus on macOS),
    // gamepad actions bypass QML and drive mpv directly over IPC.
    QObject::connect(&inputManager, &InputManager::mpvKeyRequested,
                     &mpvController, &MpvController::sendKey);
    QObject::connect(&inputManager, &InputManager::mpvKeyRequested,
                     &vcrHardware, &VcrHardwareController::recordActivity);

    QObject::connect(&mpvController, &MpvController::tapeLoadedChanged,
                     &vcrHardware, [&vcrHardware, &mpvController](const QString &, const QString &name) {
                         if (mpvController.isTvMode()) {
                             vcrHardware.setTvChannel({});
                             vcrHardware.setPlaybackState("PLAY", 0, 0, QStringLiteral("SIWWM"), false, true);
                             vcrHardware.clearTapeLoaded();   // television is not a tape
                         } else {
                             vcrHardware.setTapeLoaded(name);
                         }
                     });
    QObject::connect(&mpvController, &MpvController::tvChannelChanged,
                     &vcrHardware, [&vcrHardware](int number, const QString &name, const QString &) {
                         vcrHardware.setTvChannel(QStringLiteral("TV %1 - %2").arg(number).arg(name));
                     });

    QObject::connect(&mpvController, &MpvController::shuttleChanged,
                     &vcrHardware, &VcrHardwareController::setShuttleDirection);
    QObject::connect(&mpvController, &MpvController::pausedChanged,
                     &vcrHardware, &VcrHardwareController::setPlaybackPaused);

    QObject::connect(&mpvController, &MpvController::positionChanged,
                     &vcrHardware, [&vcrHardware, &mpvController](int position) {
                         vcrHardware.setPlaybackState("PLAY", position / 1000,
                                                      mpvController.duration() / 1000,
                                                      QStringLiteral("SIWWM"),
                                                      !mpvController.isTvMode(),
                                                      mpvController.isTvMode());
                     });
    QObject::connect(&mpvController, &MpvController::durationChanged,
                     &vcrHardware, [&vcrHardware, &mpvController](int duration) {
                         vcrHardware.setPlaybackState("PLAY", mpvController.position() / 1000,
                                                      duration / 1000,
                                                      QStringLiteral("SIWWM"),
                                                      !mpvController.isTvMode(),
                                                      mpvController.isTvMode());
                     });
    QObject::connect(&mpvController, &MpvController::playbackEnded,
                     &vcrHardware, [&vcrHardware, &mpvController](int position, int duration, const QString &reason) {
                         if (mpvController.isTvMode()) {
                             if (reason == "eof") {
                                 vcrHardware.setPlaybackState("PLAY", 0, duration / 1000,
                                                             QStringLiteral("SIWWM"), false, true);
                             } else {
                                 mpvController.clearTape();
                                 vcrHardware.clearTapeLoaded();
                                 vcrHardware.setPlaybackState("STOP", position / 1000, duration / 1000,
                                                             QStringLiteral("SIWWM"));
                             }
                         } else {
                             vcrHardware.setPlaybackState("STOP", position / 1000, duration / 1000,
                                                         QStringLiteral("SIWWM"));
                         }
                     });

    QObject::connect(&vcrHardware, &VcrHardwareController::osdRequested,
                     &mpvController, &MpvController::showVcrStatus);

    QObject::connect(&vcrHardware, &VcrHardwareController::actionReleased,
                     &inputManager, &InputManager::triggerActionReleased);
    QObject::connect(&vcrHardware, &VcrHardwareController::actionReleased,
                     &mpvController, [&mpvController](const QString &action) {
                         static const QStringList spoolActions = {"FF", "FAST_FORWARD", "FORWARD",
                                                                  "RW", "REWIND", "FAST_REWIND"};
                         if (spoolActions.contains(action.trimmed().toUpper()))
                             mpvController.releaseShuttleButton();
                     });

    // The remote's encoder seeks during playback, drives a view that captured it (games),
    // and scrolls lists everywhere else.
    QObject::connect(&mpvController, &MpvController::playbackStarting,
                     &vcrHardware, &VcrHardwareController::suspendGameSound);
    // In TV mode it changes the channel, which is scrolling rather than seeking.
    const auto watchingTv = [&mpvController] { return mpvController.playbackActive() && mpvController.isTvMode(); };
    const auto scrollTv = [&mpvController](int steps) {
        for (int i = qAbs(steps); i > 0; --i)
            mpvController.sendKey(steps > 0 ? "WHEEL_UP" : "WHEEL_DOWN");
    };
    vcrHardware.setPlaybackQuery([&mpvController, watchingTv] { return mpvController.playbackActive() && !watchingTv(); });
    QObject::connect(&vcrHardware, &VcrHardwareController::encoderScrolled,
                     &inputManager, [&inputManager, watchingTv, scrollTv](int steps) {
                         if (watchingTv())
                             scrollTv(steps);
                         else
                             inputManager.scroll(steps);
                     });
    QObject::connect(&vcrHardware, &VcrHardwareController::encoderSeeked,
                     &mpvController, [&mpvController](double seconds) {
                         if (mpvController.playbackActive())
                             mpvController.seekStep(seconds);
                     });
    QObject::connect(&vcrHardware, &VcrHardwareController::encoderTurned,
                     &mpvController, [&inputManager, &mpvController, &vcrHardware, watchingTv, scrollTv](int direction, bool fast, int seconds) {
                         if (watchingTv())
                             scrollTv(direction);
                         else if (mpvController.playbackActive())
                             mpvController.seekStep(direction * seconds);
                         else if (!vcrHardware.encoderCaptured())
                             inputManager.scroll(direction * (fast ? 3 : 1));
                     });

    QObject::connect(&vcrHardware, &VcrHardwareController::actionRequested,
                     &mpvController, [&inputManager, &mpvController, &appCore, &vcrHardware, watchingTv](const QString &action) {
                         const QString event = action.trimmed().toUpper();
                         qInfo("[vcr.input] action=%s servos=%d",
                             qPrintable(event), vcrHardware.servosAvailable() ? 1 : 0);
                         if (event == "RESET")
                             return;
                         // Television cannot be paused or spooled: these buttons work the TV set instead.
                         static const QHash<QString, QString> tvKeys = {
                             {"NEXT", "NEXT"}, {"PREV", "PREV"},
                             {"PLAY", "PLAYPAUSE"}, {"PLAY_PAUSE", "PLAYPAUSE"}, {"PLAYPAUSE", "PLAYPAUSE"}, {"PAUSE", "PLAYPAUSE"},
                             {"FF", "FORWARD"}, {"FAST_FORWARD", "FORWARD"}, {"FORWARD", "FORWARD"},
                             {"RW", "REWIND"}, {"REWIND", "REWIND"}, {"FAST_REWIND", "REWIND"},
                         };
                         if (watchingTv() && tvKeys.contains(event)) {
                             mpvController.sendKey(tvKeys.value(event));
                             return;
                         }
                         const auto skipSeconds = [&appCore](const char *key, double fallback) {
                             const double s = appCore.get_setting(QString(), key).toString().toDouble();
                             return s > 0 ? s : fallback;
                         };
                         if (event == "NEXT") {
                             if (mpvController.isDvdMenuMode())
                                 mpvController.changeChapter(1);
                             else
                                 mpvController.seekRelative(skipSeconds("skip_seconds", 30.0));
                         } else if (event == "PREV") {
                             if (mpvController.isDvdMenuMode())
                                 mpvController.changeChapter(-1);
                             else
                                 mpvController.seekRelative(-skipSeconds("skip_seconds", 30.0));
                         } else if (event == "STOP") {
                             if (mpvController.duration() > 0)
                                 vcrHardware.playEffect("stop");
                             mpvController.stopShuttle();
                             mpvController.showTransport("STOP");
                             QTimer::singleShot(400, &mpvController, [&mpvController] { mpvController.stop(); });
                         } else if (event == "STOPPED") {
                             mpvController.stop();
                         } else if (event == "EJECT_COMPLETE") {
                             mpvController.stop();
                             mpvController.clearTape();
                             vcrHardware.clearTapeLoaded();
                         } else if (event == "EJECT_STARTED") {
                             mpvController.stop();
                         } else if (event == "PLAY" || event == "PLAY_PAUSE" || event == "PLAYPAUSE" || event == "PAUSE") {
                             if (mpvController.isPaused() || mpvController.shuttling())
                                 vcrHardware.playEffect("play");
                             if (mpvController.shuttling())
                                 mpvController.stopShuttle();
                             else if (mpvController.playbackActive())
                                 mpvController.sendKey("PLAYPAUSE");
                             else if (!mpvController.replayStoppedTape()) {
                                 // Nothing playing and no stopped tape: play the highlighted item.
                                 inputManager.triggerAction("SELECT");
                                 inputManager.triggerActionReleased("SELECT");
                             }
                         } else if (event == "FF" || event == "FAST_FORWARD" || event == "FORWARD") {
                             mpvController.shuttle(1, skipSeconds("ff_seconds", 30.0), skipSeconds("spool_step", 5.0));
                         } else if (event == "RW" || event == "REWIND" || event == "FAST_REWIND") {
                             mpvController.shuttle(-1, skipSeconds("rw_seconds", 30.0), skipSeconds("spool_step", 5.0));
                         } else if (event == "+10" || event == "10_PLUS" || event == "FORWARD_10" || event == "SEEK:+10") {
                             if (mpvController.shuttling())
                                 mpvController.seekRelative(10);
                             else
                                 mpvController.sendKey("RIGHT");
                         } else if (event == "-10" || event == "10_MINUS" || event == "REWIND_10" || event == "SEEK:-10") {
                             if (mpvController.shuttling())
                                 mpvController.seekRelative(-10);
                             else
                                 mpvController.sendKey("LEFT");
                         } else if (event == "TIME_TOGGLE") {
                             vcrHardware.toggleDisplayClock();
                         } else {
                             inputManager.triggerAction(event);
                         }
                     });

    // Each module backend is wired in one call: stored for action routing, exposed to QML
    // under its context-property name, and its optional signals/slots connected by
    // introspection. The module ID lives in exactly one place per module.
    QQmlContext *ctx = engine.rootContext();

    QString startupMediaPath;
    for (int i = 0; i + 1 < appArgs.size(); ++i) {
        if (appArgs.at(i) == QStringLiteral("--play-media")) {
            startupMediaPath = appArgs.at(i + 1);
            break;
        }
    }
    ctx->setContextProperty("startupMediaPath", startupMediaPath);
    appCore.registerModule("com.240mp.local_files",  "localFilesBackend",  &localFiles,  ctx);
    appCore.registerModule("com.240mp.plex",         "plexBackend",        &plexBackend, ctx);
    appCore.registerModule("com.240mp.jellyfin",     "jellyfinBackend",    &jellyfinBackend, ctx);
    appCore.registerModule("com.240mp.emby",         "embyBackend",        &embyBackend, ctx);
    appCore.registerModule("com.240mp.ambient_mode", "ambientModeBackend", &ambientMode, ctx);
    appCore.registerModule("com.240mp.tv",            "tvBackend",          &tvBackend,    ctx);
    appCore.registerModule("com.240mp.youtube",      "youtubeBackend",     &youtubeBackend, ctx);
    appCore.registerModule("com.240mp.weather",      "weatherBackend",     &weatherBackend, ctx);
    appCore.registerModule("com.240mp.scripts",      "scriptsBackend",     &scriptsBackend, ctx);

    ctx->setContextProperty("idleTracker",   &idleTracker);
    ctx->setContextProperty("appCore",       &appCore);
    ctx->setContextProperty("mpvController", &mpvController);
    ctx->setContextProperty("inputManager",  &inputManager);
    ctx->setContextProperty("vcrHardware",   &vcrHardware);
    ctx->setContextProperty("updateManager", &updateManager);
#ifdef Q_OS_MAC
    // Target display geometry in Qt coordinates (top-left origin), so the QML
    // Window bindings position onto the chosen screen. The native fullscreen
    // call after load then nails the exact frame in AppKit coordinates.
    // QVariant(...) not a literal — a bare 0 is a null pointer constant and
    // resolves to the QObject* overload, handing QML null instead of an int.
    engine.rootContext()->setContextProperty("macScreenX",      QVariant(screenGeo.x()));
    engine.rootContext()->setContextProperty("macScreenY",      QVariant(screenGeo.y()));
    engine.rootContext()->setContextProperty("macScreenWidth",  QVariant(screenGeo.width()));
    engine.rootContext()->setContextProperty("macScreenHeight", QVariant(screenGeo.height()));
#endif

    engine.addImportPath(appRoot + "/views");

    engine.load(QUrl::fromLocalFile(appRoot + "/Main.qml"));
    if (engine.rootObjects().isEmpty()) {
        qCritical("[main] QML engine failed to load Main.qml");
        return 1;
    }

    if (QQuickWindow *rootWindow = qobject_cast<QQuickWindow *>(engine.rootObjects().first())) {
        QObject::connect(rootWindow, &QQuickWindow::afterRendering, &app, []() {
#ifdef Q_OS_LINUX
            static bool splashQuitStarted = false;
            if (splashQuitStarted)
                return;
            splashQuitStarted = true;
            QProcess::startDetached(QStringLiteral("/usr/bin/plymouth"),
                                    {QStringLiteral("quit")});
#endif
        }, Qt::QueuedConnection);
    }

    // Gamepad key events are posted straight to the root window so they reach
    // the QML focus item even when another window (mpv) holds OS focus.
    inputManager.setTargetWindow(qobject_cast<QQuickWindow *>(engine.rootObjects().first()));

#ifdef Q_OS_MAC
    if (QWindow *win = qobject_cast<QWindow *>(engine.rootObjects().first())) {
        // Move the window onto the target screen before forcing fullscreen, so
        // both Qt's and AppKit's notion of the window's screen agree.
        if (targetScreen)
            win->setScreen(targetScreen);
        win->setGeometry(screenGeo);
        win->winId(); // ensure native NSWindow is created
        forceWindowFullScreenOnScreen(reinterpret_cast<void *>(win->winId()), displayIndex);
    }
#elif defined(Q_OS_LINUX)
    // Desktop Linux (Steam Deck desktop mode, generic x86_64) only: EGLFS has
    // a single screen so displayIndex is already clamped to 0 there, but gate
    // on the platform name anyway so this can never disturb the Pi path.
    // Wayland ignores setGeometry (clients can't self-position); re-issuing
    // FullScreen after setScreen makes QtWayland send
    // xdg_toplevel.set_fullscreen(output) for the target.  On xcb the geometry
    // move plus the fullscreen re-request lands it the same way.
    if (displayIndex > 0 && targetScreen
        && (QGuiApplication::platformName() == QLatin1String("xcb")
            || QGuiApplication::platformName() == QLatin1String("wayland"))) {
        if (QWindow *win = qobject_cast<QWindow *>(engine.rootObjects().first())) {
            win->setScreen(targetScreen);
            win->setGeometry(screenGeo);
            win->setVisibility(QWindow::FullScreen);
        }
    }
#endif

    return app.exec();
}
