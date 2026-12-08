// Spike 5: ScrcpyConnection + VideoItem in a QML window (no main-app changes yet).
//   scrcpy-video-test <serial> [--start-app=+com.pkg] [--nav-crop=PX] [--dpi=N]
//                     [--no-decorations] [--server=/path] [--adb=adb]
// Mouse = touch (left), Back (right click), Home (middle click); wheel scrolls; keyboard types.
// Debug output: QT_LOGGING_RULES="virturun.scrcpy.debug=true"
#include "ControlMessages.h"
#include "ScrcpyConnection.h"
#include "VideoItem.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QTimer>

static const char *kQml = R"(
import QtQuick
import QtQuick.Window
import VirtuRun.Test

Window {
    visible: true
    width: 600
    height: 900
    color: "black"
    title: "scrcpy-video-test"
    VideoItem {
        objectName: "video"
        anchors.fill: parent
        focus: true
    }
}
)";

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    qmlRegisterType<VideoItem>("VirtuRun.Test", 1, 0, "VideoItem");

    ScrcpyConnection::Options opt;
    opt.serverFile = QStringLiteral("/usr/share/scrcpy/scrcpy-server");
    QString startApp;
    int crop = 63; // 48 dp at 210 dpi
    int dpi = 210;
    for (const QString &a : app.arguments().mid(1)) {
        if (a.startsWith("--start-app=")) startApp = a.mid(12);
        else if (a.startsWith("--nav-crop=")) crop = a.mid(11).toInt();
        else if (a.startsWith("--dpi=")) dpi = a.mid(6).toInt();
        else if (a.startsWith("--server=")) opt.serverFile = a.mid(9);
        else if (a.startsWith("--adb=")) opt.adb = a.mid(6);
        else if (a == "--no-decorations") { opt.systemDecorations = false; crop = 0; }
        else if (!a.startsWith("--")) opt.serial = a;
    }
    if (opt.serial.isEmpty()) {
        qWarning("usage: scrcpy-video-test <serial> [--start-app=+com.pkg] [--nav-crop=PX] [--dpi=N]");
        return 2;
    }

    QQmlApplicationEngine engine;
    engine.loadData(kQml);
    auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0));
    if (!win)
        return 1;
    auto *view = win->findChild<VideoItem *>("video");
    view->setCropBottom(crop);

    ScrcpyConnection *conn = nullptr;
    QTimer resetTimer; // an empty display sends no frames: ask for one after Back (temporary, moves to the session in step 4)
    resetTimer.setSingleShot(true);
    resetTimer.setInterval(400);
    QObject::connect(&resetTimer, &QTimer::timeout, &app, [&] { if (conn) conn->send(ControlMessage::resetVideo()); });

    // The window decides the display size, so the connection starts once the window has its size.
    QTimer::singleShot(300, &app, [&] {
        const QSize v(qRound(view->width()), qRound(view->height()));
        opt.newDisplay = QStringLiteral("%1x%2/%3").arg(v.width() & ~1).arg((v.height() + crop) & ~1).arg(dpi);
        qInfo().noquote() << "display" << opt.newDisplay;
        conn = new ScrcpyConnection(opt, &app);
        QObject::connect(conn, &ScrcpyConnection::frame, view, &VideoItem::setFrame);
        QObject::connect(conn, &ScrcpyConnection::status, win,
                         [win](const QString &s) { win->setTitle("scrcpy-video-test - " + s); });
        QObject::connect(conn, &ScrcpyConnection::controlReady, &app, [&] {
            if (!startApp.isEmpty())
                conn->send(ControlMessage::startApp(startApp));
        });
        QObject::connect(view, &VideoItem::message, conn, [&](const QByteArray &m) {
            if (ControlMessage::isBackRelease(m))
                resetTimer.start();
            conn->send(m);
        });
        QObject::connect(view, &VideoItem::sizeRequested, conn, [&](const QSize &s) {
            conn->send(ControlMessage::resizeDisplay(QSize(s.width(), s.height() + crop)));
        });
        conn->start();
    });

    return app.exec();
}
