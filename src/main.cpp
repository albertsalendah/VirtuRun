#include <QApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QTimer>

#include "AdbChecker.h"
#include "AdbClient.h"
#include "AppLister.h"
#include "AppSettings.h"
#include "DeviceManager.h"
#include "LaunchPolicy.h"
#include "LaunchWatcher.h"
#include "ScrcpyManager.h"
#include "SessionControls.h"
#include "TrayController.h"
#include "Uninstaller.h"
#include "Updater.h"
#include "VideoItem.h"

int main(int argc, char *argv[])
{
    // QApplication (not QGuiApplication) is required for QSystemTrayIcon.
    QApplication app(argc, argv);
    app.setApplicationName("virturun");
    app.setOrganizationName("VirtuRun");
    // Matches virturun.desktop, so the desktop shows the right icon for the window.
    QGuiApplication::setDesktopFileName(QStringLiteral("virturun"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("virturun"), QIcon(QStringLiteral(":/icons/virturun-256.png"))));

    // Closing the window must not quit the app: it lives in the tray.
    app.setQuitOnLastWindowClosed(false);

    AppSettings appSettings;
    AdbClient adb;
    adb.setAdbPath(appSettings.adbPath());
    AdbChecker adbChecker(&adb);
    DeviceManager deviceManager(&adb);
    LaunchWatcher launchWatcher(&adb);
    LaunchPolicy launchPolicy;
    ScrcpyManager scrcpyManager(&appSettings, &adb);
    Uninstaller uninstaller(&adb, &deviceManager);
    SessionControls sessionControls(&adb, &scrcpyManager);
    AppLister appLister(&adb, &deviceManager);
    Updater updater;

    // A new adb path in Settings works at once (no restart): look again for adb and for phones.
    QObject::connect(&appSettings, &AppSettings::adbPathChanged, &adb, [&]() {
        adb.setAdbPath(appSettings.adbPath());
        adbChecker.check();
        deviceManager.refresh();
    });

    // Watch the launch log of whichever device is selected.
    QObject::connect(&deviceManager, &DeviceManager::selectedSerialChanged, &launchWatcher,
                     [&]() { launchWatcher.setSerial(deviceManager.selectedSerial()); });

    // Remember the launched activity first (this connection runs before the policy's).
    QObject::connect(&launchWatcher, &LaunchWatcher::launchDetected, &scrcpyManager,
                     [&](const QString &package, const QString &activity) {
                         scrcpyManager.rememberActivity(package, activity);
                     });

    // A detected launch goes through the policy: allowed apps open in scrcpy,
    // ignored ones do nothing, and new ones ask the user first.
    QObject::connect(&launchWatcher, &LaunchWatcher::launchDetected, &launchPolicy,
                     [&](const QString &package) { launchPolicy.handleLaunch(package); });
    QObject::connect(&launchPolicy, &LaunchPolicy::openRequested, &scrcpyManager,
                     [&](const QString &package) {
                         scrcpyManager.start(deviceManager.selectedSerial(), package);
                     });
    // scrcpy restarts the app itself; the watcher must not treat that as a new Run.
    QObject::connect(&scrcpyManager, &ScrcpyManager::launching, &launchWatcher,
                     [&](const QString &package) { launchWatcher.ignoreNextLaunch(package); });

    // Close the scrcpy window first if it is showing the app being uninstalled.
    QObject::connect(&uninstaller, &Uninstaller::aboutToUninstall, &scrcpyManager,
                     [&](const QString &package) {
                         if (scrcpyManager.running() && scrcpyManager.package() == package)
                             scrcpyManager.stop();
                     });

    // "Open app" starts the app by hand; the watcher must not treat that as a new Run
    // (it would restart the whole scrcpy window).
    QObject::connect(&sessionControls, &SessionControls::openingApp, &launchWatcher,
                     [&](const QString &package) { launchWatcher.ignoreNextLaunch(package); });

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("appSettings", &appSettings);
    engine.rootContext()->setContextProperty("adbChecker", &adbChecker);
    engine.rootContext()->setContextProperty("deviceManager", &deviceManager);
    engine.rootContext()->setContextProperty("launchWatcher", &launchWatcher);
    engine.rootContext()->setContextProperty("scrcpyManager", &scrcpyManager);
    engine.rootContext()->setContextProperty("launchPolicy", &launchPolicy);
    engine.rootContext()->setContextProperty("uninstaller", &uninstaller);
    engine.rootContext()->setContextProperty("sessionControls", &sessionControls);
    engine.rootContext()->setContextProperty("appLister", &appLister);
    engine.rootContext()->setContextProperty("updater", &updater);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, []() { QCoreApplication::exit(-1); },
                     Qt::QueuedConnection);
    engine.loadFromModule("VirtuRun", "Main");

    if (engine.rootObjects().isEmpty())
        return -1;

    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    TrayController tray(window);
    tray.show();

    // No window opens at start, so tell the user the app is running.
    QTimer::singleShot(1000, &tray, [&]() {
        // A missing adb matters more than the "is running" note, and is shown even if that is off.
        if (adbChecker.missing()) {
            tray.notify(QObject::tr("adb not found"),
                        QObject::tr("VirtuRun needs adb to reach the phone. Click here to see how to install it."));
            return;
        }
        if (!appSettings.startupNotification())
            return;
        tray.notify(QObject::tr("VirtuRun is running"),
                    QObject::tr("It runs in the system tray. Click the tray icon to open the window."));
    });

    // The phone's picture goes straight from the session to the video item (not through QML),
    // and the item's mouse and keyboard input goes straight back.
    auto *video = window->findChild<VideoItem *>(QStringLiteral("video"));
    if (video) {
        QObject::connect(&scrcpyManager, &ScrcpyManager::frame, video, &VideoItem::setFrame);
        QObject::connect(&scrcpyManager, &ScrcpyManager::sessionEnded, video, &VideoItem::clear);
        QObject::connect(video, &VideoItem::message, &scrcpyManager, &ScrcpyManager::sendControl);
        QObject::connect(video, &VideoItem::sizeRequested, &scrcpyManager,
                         &ScrcpyManager::requestDisplaySize);
    }
    // Run in Android Studio: the window comes up as soon as the app is on screen.
    QObject::connect(&scrcpyManager, &ScrcpyManager::viewerShown, &tray, &TrayController::showWindow);

    // A new app needs an answer: pop the window up, or just notify, per the setting.
    QObject::connect(&launchPolicy, &LaunchPolicy::promptNeeded, &tray,
                     [&](const QString &package) {
                         if (launchPolicy.popupWindow())
                             tray.showWindow();
                         else
                             tray.notify(QObject::tr("New app detected"),
                                         package + QObject::tr("\nClick to allow or ignore it."));
                     });

    // A newer version on GitHub: only asked at start if the user turned that on.
    QObject::connect(&updater, &Updater::updateFound, &tray, [&](const QString &text) {
        tray.notify(QObject::tr("VirtuRun update available"),
                    text + QObject::tr("\nClick here, then open Settings to update."));
    });
    QTimer::singleShot(4000, &updater, [&]() {
        if (appSettings.checkUpdatesAtStart())
            updater.checkAtStart();
    });

    adbChecker.check();
    deviceManager.start();

    return app.exec();
}
