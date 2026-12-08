// Spike 1: speak the real scrcpy 5.0.1 protocol and print what arrives.
// No decoding yet. Usage:
//   scrcpy-spike <serial> [--new-display=WxH/DPI] [--no-decorations]
//                [--start-app=+com.pkg] [--resize=WxH]
//                [--server=/path/to/scrcpy-server] [--adb=adb] [--packets=N]
#include <QCoreApplication>
#include <QProcess>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextStream>

static QTextStream out(stdout);
static QString g_adb = "adb";
static QString g_serial;

static const char *kVersion = "5.0.1";
static const char *kRemoteJar = "/data/local/tmp/scrcpy-server-spike.jar";

static bool adb(const QStringList &args, QString *output = nullptr, int timeoutMs = 15000)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(g_adb, QStringList{"-s", g_serial} + args);
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        out << "adb timeout: " << args.join(' ') << "\n" << Qt::flush;
        return false;
    }
    const QString text = QString::fromUtf8(p.readAll()).trimmed();
    if (output) *output = text;
    if (p.exitCode() != 0) {
        out << "adb failed (" << p.exitCode() << "): " << args.join(' ') << "\n" << text << "\n" << Qt::flush;
        return false;
    }
    return true;
}

static bool readFully(QTcpSocket *s, char *buf, qint64 len, int timeoutMs)
{
    qint64 got = 0;
    while (got < len) {
        if (s->bytesAvailable() == 0 && !s->waitForReadyRead(timeoutMs))
            return false;
        const qint64 r = s->read(buf + got, len - got);
        if (r < 0) return false;
        got += r;
    }
    return true;
}

static quint32 be32(const uchar *p) { return (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | p[3]; }
static quint64 be64(const uchar *p) { return (quint64(be32(p)) << 32) | be32(p + 4); }

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QString serverFile = "/usr/share/scrcpy/scrcpy-server";
    QString newDisplay;
    bool noDecorations = false;
    QString startApp;
    int resizeW = 0, resizeH = 0;
    int maxPackets = 40;

    const QStringList args = app.arguments().mid(1);
    for (const QString &a : args) {
        if (a.startsWith("--server=")) serverFile = a.mid(9);
        else if (a.startsWith("--adb=")) g_adb = a.mid(6);
        else if (a.startsWith("--new-display=")) newDisplay = a.mid(14);
        else if (a.startsWith("--packets=")) maxPackets = a.mid(10).toInt();
        else if (a.startsWith("--start-app=")) startApp = a.mid(12);
        else if (a.startsWith("--resize=")) {
            const QStringList wh = a.mid(9).split('x');
            if (wh.size() == 2) { resizeW = wh[0].toInt(); resizeH = wh[1].toInt(); }
        }
        else if (a == "--no-decorations") noDecorations = true;
        else if (!a.startsWith("--")) g_serial = a;
    }
    if (g_serial.isEmpty()) {
        out << "usage: scrcpy-spike <serial> [--new-display=WxH/DPI] [--no-decorations]\n" << Qt::flush;
        return 2;
    }

    // 1. push the server
    out << "[1] push server\n" << Qt::flush;
    if (!adb({"push", serverFile, kRemoteJar})) return 1;

    // 2. listen locally, then ask adb to forward the device's abstract socket to us (reverse tunnel)
    QTcpServer listener;
    if (!listener.listen(QHostAddress::LocalHost, 0)) {
        out << "listen failed\n" << Qt::flush;
        return 1;
    }
    const quint32 scid = QRandomGenerator::global()->generate() & 0x7FFFFFFF;
    const QString scidHex = QString("%1").arg(scid, 8, 16, QChar('0'));
    const QString sockName = "scrcpy_" + scidHex;
    out << "[2] reverse tunnel " << sockName << " -> tcp:" << listener.serverPort() << "\n" << Qt::flush;
    if (!adb({"reverse", "localabstract:" + sockName, "tcp:" + QString::number(listener.serverPort())}))
        return 1;

    // 3. start the server (stays running; its log goes to our console)
    QStringList serverArgs{"-s", g_serial, "shell",
        QString("CLASSPATH=") + kRemoteJar, "app_process", "/", "com.genymobile.scrcpy.Server", kVersion,
        "scid=" + scidHex, "log_level=info", "audio=false", "max_size=1024"};
    if (!newDisplay.isEmpty()) {
        serverArgs << "new_display=" + newDisplay << "flex_display=true";
        if (noDecorations) serverArgs << "vd_system_decorations=false";
    }
    out << "[3] start server\n" << Qt::flush;
    QProcess server;
    server.setProcessChannelMode(QProcess::ForwardedChannels);
    server.start(g_adb, serverArgs);

    // 4. accept: video first, then control (audio is off)
    if (!listener.waitForNewConnection(15000)) {
        out << "no video connection from server\n" << Qt::flush;
        server.kill();
        adb({"reverse", "--remove", "localabstract:" + sockName});
        return 1;
    }
    QTcpSocket *video = listener.nextPendingConnection();
    out << "[4] video socket connected\n" << Qt::flush;
    QTcpSocket *control = nullptr;
    if (listener.hasPendingConnections() || listener.waitForNewConnection(5000)) {
        control = listener.nextPendingConnection();
        out << "    control socket connected\n" << Qt::flush;
    } else {
        out << "    no control socket\n" << Qt::flush;
    }

    // 5. device meta (64 bytes), codec id (u32)
    char name[64];
    uchar b[12];
    if (!readFully(video, name, 64, 10000)) { out << "no device meta\n" << Qt::flush; goto done; }
    name[63] = 0;
    out << "[5] device name: " << name << "\n" << Qt::flush;
    if (!readFully(video, reinterpret_cast<char *>(b), 4, 10000)) { out << "no codec id\n" << Qt::flush; goto done; }
    out << "    codec id: 0x" << QString::number(be32(b), 16) << (be32(b) == 0x68323634 ? " (h264)" : "") << "\n" << Qt::flush;

    // control messages (type byte first; see control/ControlMessage.java)
    if (control && !startApp.isEmpty()) {
        // START_APP = 16, then a 1-byte length and the UTF-8 name ("+" prefix = force-stop first)
        const QByteArray n = startApp.toUtf8().left(255);
        QByteArray m;
        m.append(char(16));
        m.append(char(n.size()));
        m.append(n);
        control->write(m);
        control->flush();
        out << "    sent START_APP " << startApp << "\n" << Qt::flush;
    }

    // 6. session packets and media packets
    out << "[6] reading packets (touch the phone screen if nothing arrives)\n" << Qt::flush;
    for (int i = 0; i < maxPackets;) {
        if (!readFully(video, reinterpret_cast<char *>(b), 12, 30000)) { out << "stream ended or timeout\n" << Qt::flush; break; }
        if (b[0] & 0x80) {
            out << "    SESSION  " << be32(b + 4) << "x" << be32(b + 8)
                << (b[3] & 1 ? "  (client resized)" : "") << "\n" << Qt::flush;
            continue;
        }
        const bool config = b[0] & 0x40;
        const bool key = b[0] & 0x20;
        const quint64 pts = be64(b) & 0x1FFFFFFFFFFFFFFFULL;
        const quint32 size = be32(b + 8);
        QByteArray payload(int(size), 0);
        if (!readFully(video, payload.data(), size, 10000)) { out << "short packet\n" << Qt::flush; break; }
        if (i == 10 && control && resizeW > 0) {
            // RESIZE_DISPLAY = 21, then width and height as big-endian u16
            QByteArray m;
            m.append(char(21));
            m.append(char(resizeW >> 8)); m.append(char(resizeW & 0xFF));
            m.append(char(resizeH >> 8)); m.append(char(resizeH & 0xFF));
            control->write(m);
            control->flush();
            out << "    sent RESIZE_DISPLAY " << resizeW << "x" << resizeH << "\n" << Qt::flush;
        }
        out << "    PACKET #" << i++ << (config ? " config" : "") << (key ? " key" : "")
            << " pts=" << pts << " size=" << size << "\n" << Qt::flush;
    }

done:
    server.kill();
    server.waitForFinished(2000);
    adb({"reverse", "--remove", "localabstract:" + sockName});
    out << "done\n" << Qt::flush;
    return 0;
}
