#include "ScrcpyConnection.h"

#include "ControlMessages.h"
#include "H264Decoder.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>

// Debug output: QT_LOGGING_RULES="virturun.scrcpy.debug=true"
Q_LOGGING_CATEGORY(lcScrcpy, "virturun.scrcpy", QtInfoMsg)

namespace {
// Own file name, so a running scrcpy program does not clash with it.
const QString kRemoteJar = QStringLiteral("/data/local/tmp/virturun-server.jar");
constexpr int kAdbTimeoutMs = 15000;
constexpr int kVideoAcceptMs = 15000;
constexpr int kControlAcceptMs = 5000;
} // namespace

ScrcpyConnection::ScrcpyConnection(const Options &options, QObject *parent)
    : QThread(parent), m_opt(options)
{
}

ScrcpyConnection::~ScrcpyConnection()
{
    stop();
    wait(8000);
    // The socket may still be on its way to adoptControl(); deliver that first.
    QCoreApplication::sendPostedEvents(this, QEvent::MetaCall);
    delete m_control;
}

void ScrcpyConnection::stop()
{
    m_stop = true;
}

bool ScrcpyConnection::controlConnected() const
{
    return m_control && m_control->state() == QAbstractSocket::ConnectedState;
}

bool ScrcpyConnection::send(const QByteArray &message)
{
    if (!controlConnected())
        return false;
    return m_control->write(message) == message.size();
}

void ScrcpyConnection::fail(const QString &reason)
{
    qCInfo(lcScrcpy) << "failed:" << reason;
    emit status(reason);
    emit failed(reason);
}

void ScrcpyConnection::run()
{
    if (!QFileInfo::exists(m_opt.serverFile))
        return fail(tr("scrcpy server file not found: %1").arg(m_opt.serverFile));

    // 1. push the server file
    emit status(tr("Pushing server..."));
    QString out;
    if (!adb({QStringLiteral("push"), m_opt.serverFile, kRemoteJar}, &out))
        return fail(tr("adb push failed: %1").arg(out));

    // 2. local listener + reverse tunnel (the server connects to us)
    QTcpServer listener;
    if (!listener.listen(QHostAddress::LocalHost, 0))
        return fail(tr("Could not open a local port."));
    const quint32 scid = QRandomGenerator::global()->generate() & 0x7FFFFFFF;
    const QString scidHex = QStringLiteral("%1").arg(scid, 8, 16, QLatin1Char('0'));
    const QString socketName = QStringLiteral("localabstract:scrcpy_") + scidHex;
    if (!adb({QStringLiteral("reverse"), socketName,
              QStringLiteral("tcp:") + QString::number(listener.serverPort())}, &out))
        return fail(tr("adb reverse failed: %1").arg(out));

    // 3. start the server; it stays running as long as this process does
    QStringList serverArgs{
        QStringLiteral("-s"), m_opt.serial, QStringLiteral("shell"),
        QStringLiteral("CLASSPATH=") + kRemoteJar, QStringLiteral("app_process"), QStringLiteral("/"),
        QStringLiteral("com.genymobile.scrcpy.Server"), QString::fromLatin1(kServerVersion),
        QStringLiteral("scid=") + scidHex, QStringLiteral("log_level=info"),
        QStringLiteral("audio=false"), QStringLiteral("clipboard_autosync=false"),
        QStringLiteral("new_display=") + m_opt.newDisplay, QStringLiteral("flex_display=true")};
    if (!m_opt.systemDecorations)
        serverArgs << QStringLiteral("vd_system_decorations=false");

    QProcess server;
    server.setProcessChannelMode(QProcess::MergedChannels); // read in pollServerOutput()
    m_server = &server;
    server.start(m_opt.adb, serverArgs);
    emit status(tr("Starting server..."));

    // video first, then control (audio is off)
    QTcpSocket *video = accept(listener, server, kVideoAcceptMs);
    QTcpSocket *control = video ? accept(listener, server, kControlAcceptMs) : nullptr;
    if (video && control) {
        streamVideo(video, control);
    } else if (!m_stop) {
        pollServerOutput();
        fail(m_lastServerError.isEmpty() ? tr("The scrcpy server did not connect.")
                                         : tr("The scrcpy server did not connect: %1").arg(m_lastServerError));
    }

    server.kill();
    server.waitForFinished(2000);
    m_server = nullptr;
    adb({QStringLiteral("reverse"), QStringLiteral("--remove"), socketName});
}

void ScrcpyConnection::streamVideo(QTcpSocket *video, QTcpSocket *control)
{
    // The control socket is used from the owner's thread (send()).
    control->setParent(nullptr);
    control->moveToThread(thread());
    QMetaObject::invokeMethod(this, [this, control] { adoptControl(control); }, Qt::QueuedConnection);

    // Device name (64 bytes) and codec id (4 bytes).
    char name[64];
    uchar hdr[12];
    if (!readFully(video, name, sizeof name) || !readFully(video, reinterpret_cast<char *>(hdr), 4))
        return fail(tr("The scrcpy server sent no device information."));
    name[sizeof name - 1] = 0;
    emit status(tr("Connected: %1").arg(QString::fromUtf8(name)));

    H264Decoder decoder;
    QByteArray config; // SPS/PPS, glued in front of the next packet
    while (!m_stop) {
        pollServerOutput();
        if (!readFully(video, reinterpret_cast<char *>(hdr), sizeof hdr))
            break;
        if (hdr[0] & 0x80) { // session packet: video size (the decoded frames carry it too)
            qCDebug(lcScrcpy, "session: %ux%u", ControlMessage::be32(hdr + 4), ControlMessage::be32(hdr + 8));
            continue;
        }
        const bool isConfig = hdr[0] & 0x40;
        QByteArray payload(int(ControlMessage::be32(hdr + 8)), 0);
        if (!readFully(video, payload.data(), payload.size()))
            break;
        if (isConfig) {
            qCDebug(lcScrcpy, "config packet, %d bytes", int(payload.size()));
            config = payload;
            continue;
        }
        if (!config.isEmpty()) {
            payload.prepend(config);
            config.clear();
        }
        QImage img;
        if (decoder.decode(payload, img))
            emit frame(img);
        else
            qCDebug(lcScrcpy, "no picture from packet of %d bytes", int(payload.size()));
    }
    if (!m_stop)
        fail(tr("The video stream ended."));
}

void ScrcpyConnection::adoptControl(QTcpSocket *control)
{
    if (m_stop) { // stopped while the socket was on its way
        delete control;
        return;
    }
    control->setParent(this);
    m_control = control;
    connect(control, &QTcpSocket::readyRead, control, [control] { control->readAll(); }); // drop device messages
    emit controlReady();
}

QTcpSocket *ScrcpyConnection::accept(QTcpServer &listener, QProcess &server, int timeoutMs)
{
    for (int waited = 0; waited < timeoutMs && !m_stop; waited += 200) {
        if (listener.hasPendingConnections() || listener.waitForNewConnection(200))
            return listener.nextPendingConnection();
        pollServerOutput();
        if (server.waitForFinished(0)) { // adb or the server ended without connecting
            pollServerOutput();
            return nullptr;
        }
    }
    return nullptr;
}

// Reads what the server printed so far: its log lines go to the terminal, the id of the
// virtual display is passed on, and the last error is kept to explain a failed start.
void ScrcpyConnection::pollServerOutput()
{
    if (!m_server)
        return;
    m_server->waitForReadyRead(0);
    m_serverOutput += m_server->readAllStandardOutput();

    static const QRegularExpression display(QStringLiteral(R"(New display: .*\(id=(\d+)\))"));
    int newline;
    while ((newline = m_serverOutput.indexOf('\n')) >= 0) {
        const QString line = QString::fromUtf8(m_serverOutput.left(newline)).trimmed();
        m_serverOutput.remove(0, newline + 1);
        if (line.isEmpty())
            continue;
        qCInfo(lcScrcpy, "%s", qPrintable(line));
        const auto m = display.match(line);
        if (m.hasMatch())
            emit displayCreated(m.captured(1).toInt());
        else if (line.contains(QLatin1String("ERROR")))
            m_lastServerError = line;
    }
}

// Waits for `length` bytes. A quiet stream is normal (the encoder only sends a picture when
// something changes, so a phone that is left alone sends nothing for minutes); only a closed
// connection ends the wait.
bool ScrcpyConnection::readFully(QTcpSocket *socket, char *buffer, qint64 length)
{
    qint64 got = 0;
    while (got < length && !m_stop) {
        if (socket->bytesAvailable() == 0 && !socket->waitForReadyRead(200)) {
            if (socket->state() != QAbstractSocket::ConnectedState)
                return false;
            continue;
        }
        const qint64 r = socket->read(buffer + got, length - got);
        if (r < 0)
            return false;
        got += r;
    }
    return got == length;
}

bool ScrcpyConnection::adb(const QStringList &args, QString *output)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(m_opt.adb, QStringList{QStringLiteral("-s"), m_opt.serial} + args);
    if (!p.waitForFinished(kAdbTimeoutMs)) {
        const bool started = p.state() != QProcess::NotRunning;
        p.kill();
        if (output)
            *output = started ? tr("timed out") : tr("adb could not be started (%1)").arg(m_opt.adb);
        return false;
    }
    if (output)
        *output = QString::fromUtf8(p.readAll()).trimmed().section(QLatin1Char('\n'), -1);
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}
