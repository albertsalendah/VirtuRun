// Spike 4: test ScrcpyConnection on its own (no window). Prints status and frame sizes.
//   scrcpy-conn-test <serial> [--seconds=N] [--new-display=WxH/DPI] [--start-app=+com.pkg]
//                    [--resize=WxH] [--no-decorations] [--server=/path] [--adb=adb]
// Debug output: QT_LOGGING_RULES="virturun.scrcpy.debug=true"
#include "ControlMessages.h"
#include "ScrcpyConnection.h"

#include <QCoreApplication>
#include <QTextStream>
#include <QTimer>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTextStream out(stdout);

    ScrcpyConnection::Options opt;
    opt.serverFile = QStringLiteral("/usr/share/scrcpy/scrcpy-server");
    opt.newDisplay = QStringLiteral("600x960/210");
    QString startApp;
    QSize resize;
    int seconds = 10;
    for (const QString &a : app.arguments().mid(1)) {
        if (a.startsWith("--seconds=")) seconds = a.mid(10).toInt();
        else if (a.startsWith("--new-display=")) opt.newDisplay = a.mid(14);
        else if (a.startsWith("--start-app=")) startApp = a.mid(12);
        else if (a.startsWith("--server=")) opt.serverFile = a.mid(9);
        else if (a.startsWith("--adb=")) opt.adb = a.mid(6);
        else if (a.startsWith("--resize=")) {
            const QStringList wh = a.mid(9).split('x');
            if (wh.size() == 2) resize = QSize(wh[0].toInt(), wh[1].toInt());
        }
        else if (a == "--no-decorations") opt.systemDecorations = false;
        else if (!a.startsWith("--")) opt.serial = a;
    }
    if (opt.serial.isEmpty()) {
        out << "usage: scrcpy-conn-test <serial> [--seconds=N] [--new-display=WxH/DPI] [--start-app=+com.pkg] [--resize=WxH]\n" << Qt::flush;
        return 2;
    }

    ScrcpyConnection conn(opt);
    int frames = 0;
    QSize lastSize;
    bool failed = false;

    QObject::connect(&conn, &ScrcpyConnection::status, &app,
                     [&](const QString &s) { out << "status: " << s << "\n" << Qt::flush; });
    QObject::connect(&conn, &ScrcpyConnection::failed, &app, [&](const QString &) { failed = true; });
    QObject::connect(&conn, &ScrcpyConnection::frame, &app, [&](const QImage &img) {
        ++frames;
        if (img.size() != lastSize) {
            lastSize = img.size();
            out << "frame #" << frames << ": size " << img.width() << "x" << img.height() << "\n" << Qt::flush;
        }
    });
    QObject::connect(&conn, &ScrcpyConnection::controlReady, &app, [&] {
        out << "control ready\n" << Qt::flush;
        if (!startApp.isEmpty())
            out << "sent start-app: " << conn.send(ControlMessage::startApp(startApp)) << "\n" << Qt::flush;
        if (resize.isValid())
            QTimer::singleShot(2000, &app, [&] {
                out << "sent resize: " << conn.send(ControlMessage::resizeDisplay(resize)) << "\n" << Qt::flush;
            });
    });
    QObject::connect(&conn, &QThread::finished, &app, &QCoreApplication::quit);
    QTimer::singleShot(seconds * 1000, &app, [&] { conn.stop(); });

    conn.start();
    app.exec();
    out << "done: " << frames << " frames, last size " << lastSize.width() << "x" << lastSize.height()
        << (failed ? ", FAILED" : "") << "\n" << Qt::flush;
    return frames > 0 && !failed ? 0 : 1;
}
