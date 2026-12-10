#include "ScrcpyManager.h"

#include "AppSettings.h"
#include "ControlMessages.h"
#include "DisplayMover.h"
#include "ScrcpyConnection.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {
constexpr int kStopTimeoutMs = 3000;
// The Android navigation bar is 48 dp high.
constexpr int kNavigationBarDp = 48;
} // namespace

ScrcpyManager::ScrcpyManager(AppSettings *settings, AdbClient *adb, QObject *parent)
    : QObject(parent), m_settings(settings), m_mover(new DisplayMover(adb, this))
{
    // If scrcpy ignores the polite stop request, kill it.
    m_killTimer.setSingleShot(true);
    m_killTimer.setInterval(kStopTimeoutMs);
    connect(&m_killTimer, &QTimer::timeout, this, [this]() {
        if (m_proc)
            m_proc->kill();
    });

    // Back on the app's root screen closes the app and leaves the display empty. The encoder
    // only sends a picture when something changes, so the viewer would keep showing the old
    // one until it asks for a fresh picture.
    m_resetTimer.setSingleShot(true);
    m_resetTimer.setInterval(400);
    connect(&m_resetTimer, &QTimer::timeout, this, [this]() {
        if (m_conn)
            m_conn->send(ControlMessage::resetVideo());
    });
}

ScrcpyManager::~ScrcpyManager()
{
    if (m_conn) {
        m_conn->disconnect(this);
        m_conn->stop();
        m_conn->wait(8000);
        delete m_conn;
        m_conn = nullptr;
    }
    if (m_proc) {
        m_proc->disconnect(this);
        m_proc->kill();
        m_proc->waitForFinished(500);
    }
}

QStringList ScrcpyManager::buildArgs(const QString &serial, const QString &package,
                                     const QSize &size, int dpi)
{
    QStringList args{
        QStringLiteral("-s"), serial,
        QStringLiteral("--new-display=%1x%2/%3").arg(size.width()).arg(size.height()).arg(dpi),
        QStringLiteral("-x"), // resize the virtual display with the window
        QStringLiteral("--window-title=") + (package.isEmpty() ? QStringLiteral("VirtuRun") : package),
    };
    if (!package.isEmpty())
        args << QStringLiteral("--start-app=+") + package; // "+" force-stops the app first
    return args;
}

bool ScrcpyManager::controlAvailable() const
{
    return m_conn && m_conn->controlConnected();
}

void ScrcpyManager::start(const QString &serial, const QString &package)
{
    if (serial.isEmpty() || package.isEmpty())
        return;
    begin({serial, package});
}

void ScrcpyManager::startScreen(const QString &serial)
{
    if (serial.isEmpty())
        return;
    begin({serial, QString()});
}

void ScrcpyManager::begin(const Request &request)
{
    if (running()) {
        // Own viewer on the same phone with its display up: the new app is moved into the
        // open session, which stays as it is (no new window, no restart).
        if (m_conn && m_settings->keepAttached() && !request.package.isEmpty()
            && request.serial == m_serial && m_displayId >= 0 && m_conn->controlConnected()) {
            attach(request.package);
            return;
        }
        // Restart: stop the open session first, then start the new one when it ends.
        m_pending = request;
        stop();
        return;
    }
    startNow(request);
}

void ScrcpyManager::stop()
{
    if (m_conn) {
        m_conn->stop(); // finished() follows
        return;
    }
    if (!m_proc)
        return;
    m_proc->terminate();
    m_killTimer.start();
}

void ScrcpyManager::startNow(const Request &request)
{
    setPackage(request.package);
    m_serial = request.serial;
    setDisplayId(-1);
    m_lastSize = QSize();
    m_buffer.clear();
    m_tail.clear();

    if (!request.package.isEmpty())
        emit launching(request.package);

    if (m_settings->ownClient())
        startOwn(request);
    else
        startProgram(request);
}

// ---------------------------------------------------------------- scrcpy program mode
void ScrcpyManager::startProgram(const Request &request)
{
    const QString scrcpyPath = m_settings->scrcpyPath();
    const QSize size = m_settings->windowSize();
    const int dpi = m_settings->dpi();

    auto *proc = new QProcess(this);
    m_proc = proc;
    proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(proc, &QProcess::started, this, [this]() {
        setStatus(m_package.isEmpty() ? tr("Showing the phone screen in scrcpy.")
                                      : tr("Showing %1 in scrcpy.").arg(m_package));
    });
    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
        m_buffer += proc->readAllStandardOutput();
        int newline;
        while ((newline = m_buffer.indexOf('\n')) >= 0) {
            handleOutput(QString::fromUtf8(m_buffer.left(newline)).trimmed());
            m_buffer.remove(0, newline + 1);
        }
    });
    connect(proc, &QProcess::errorOccurred, this, [this, proc, scrcpyPath](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        setStatus(tr("scrcpy not found (%1). Install it or set its path.").arg(scrcpyPath));
        proc->deleteLater();
        m_proc = nullptr;
        m_pending.reset();
        emit runningChanged();
    });
    connect(proc, &QProcess::finished, this,
            [this, proc](int exitCode, QProcess::ExitStatus status) {
                m_killTimer.stop();
                saveSize();

                const bool failed = status != QProcess::NormalExit || exitCode != 0;
                if (failed && !m_tail.isEmpty())
                    setStatus(tr("scrcpy stopped: %1").arg(m_tail.last()));
                else if (failed && !m_pending)
                    setStatus(tr("scrcpy stopped unexpectedly."));
                else
                    setStatus(tr("No scrcpy session."));

                proc->deleteLater();
                m_proc = nullptr;
                setDisplayId(-1);
                emit runningChanged();

                if (m_pending) {
                    const Request next = *m_pending;
                    m_pending.reset();
                    startNow(next);
                }
            });

    setStatus(request.package.isEmpty() ? tr("Starting scrcpy...")
                                        : tr("Starting scrcpy for %1...").arg(request.package));
    proc->start(scrcpyPath, buildArgs(request.serial, request.package, size, dpi));
    emit runningChanged();
}

void ScrcpyManager::handleOutput(const QString &line)
{
    if (line.isEmpty())
        return;

    // "[server] INFO: New display: 600x960/210 (id=4)" gives the virtual display's id.
    static const QRegularExpression display(QStringLiteral(R"(New display: .*\(id=(\d+)\))"));
    const auto d = display.match(line);
    if (d.hasMatch()) {
        setDisplayId(d.captured(1).toInt());
        return;
    }

    // With -x, scrcpy prints the window size on every resize, e.g.
    // "INFO: Texture (VA-API): 820x984". Remember the last one.
    static const QRegularExpression texture(QStringLiteral(R"(Texture .*: (\d+)x(\d+))"));
    const auto m = texture.match(line);
    if (m.hasMatch()) {
        const QSize size(m.captured(1).toInt(), m.captured(2).toInt());
        if (size.width() >= 100 && size.height() >= 100)
            m_lastSize = size;
        return;
    }

    // Keep error lines to explain a failed start.
    if (line.startsWith(QLatin1String("ERROR")))
        m_tail.append(line);
}

void ScrcpyManager::saveSize()
{
    if (!m_lastSize.isValid())
        return;
    m_settings->setWindowSize(m_lastSize);
}

// ---------------------------------------------------------------- own viewer mode
// The scrcpy server file is part of the program (a Qt resource). It is unpacked once into
// the cache folder.
QString ScrcpyManager::prepareServerFile()
{
    QFile resource(QStringLiteral(":/scrcpy/scrcpy-server"));
    if (!resource.exists())
        return QString();

    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    QDir().mkpath(dir);
    const QString path = dir + QStringLiteral("/scrcpy-server-") + QString::fromLatin1(ScrcpyConnection::kServerVersion);

    if (QFileInfo(path).size() == resource.size())
        return path;
    QFile::remove(path);
    return resource.copy(path) ? path : QString();
}

void ScrcpyManager::startOwn(const Request &request)
{
    const QString serverFile = prepareServerFile();
    if (serverFile.isEmpty()) {
        setStatus(tr("Could not unpack the scrcpy server file."));
        return;
    }

    const int dpi = m_settings->dpi();
    const QSize size = m_settings->windowSize();
    setCrop(m_settings->hideNavigationBar() ? int(kNavigationBarDp * dpi / 160.0 + 0.5) : 0);

    ScrcpyConnection::Options opt;
    opt.adb = m_settings->adbPath();
    opt.serial = request.serial;
    opt.serverFile = serverFile;
    // The picture shows the display without the cropped rows, so the display is that much taller.
    opt.newDisplay = QStringLiteral("%1x%2/%3")
                         .arg(size.width() & ~1)
                         .arg((size.height() + m_crop) & ~1)
                         .arg(dpi);

    m_gotFrame = false;
    m_failure.clear();
    m_attachMode = m_settings->keepAttached() && !request.package.isEmpty();
    m_fallbackPending = false;
    emit viewerStarting();

    auto *conn = new ScrcpyConnection(opt, this);
    m_conn = conn;

    // These signals come from the connection's thread; the lambdas run in this thread.
    connect(conn, &ScrcpyConnection::status, this, [this, conn](const QString &text) {
        if (conn == m_conn && !m_gotFrame)
            setStatus(text);
    });
    connect(conn, &ScrcpyConnection::failed, this, [this, conn](const QString &reason) {
        if (conn == m_conn)
            m_failure = reason;
    });
    connect(conn, &ScrcpyConnection::frame, this, [this, conn](const QImage &image) {
        if (conn != m_conn)
            return;
        if (!m_gotFrame) {
            m_gotFrame = true;
            setStatus(m_package.isEmpty() ? tr("Showing the phone screen in VirtuRun.")
                                          : tr("Showing %1 in VirtuRun.").arg(m_package));
            emit viewerShown();
        }
        emit frame(image);
    });
    connect(conn, &ScrcpyConnection::displayCreated, this, [this, conn](int id) {
        if (conn != m_conn)
            return;
        setDisplayId(id);
        if (m_attachMode)
            attach(m_package);
    });
    connect(conn, &ScrcpyConnection::controlReady, this, [this, conn]() {
        if (conn != m_conn)
            return;
        emit controlAvailableChanged();
        if (m_package.isEmpty()) {
            // Nothing to start: show the display's home screen (an empty display sends no picture).
            conn->send(ControlMessage::key(ControlMessage::Down, ControlMessage::KeyHome));
            conn->send(ControlMessage::key(ControlMessage::Up, ControlMessage::KeyHome));
        } else if (!m_attachMode) {
            // "+" force-stops the app first, so it starts fresh on the new display.
            conn->send(ControlMessage::startApp(QLatin1Char('+') + m_package));
        } else if (m_fallbackPending) { // the app could not be moved while control was not up yet
            m_fallbackPending = false;
            conn->send(ControlMessage::startApp(QLatin1Char('+') + m_package));
        }
    });
    connect(conn, &QThread::finished, this, [this, conn]() { onConnectionFinished(conn); });

    setStatus(request.package.isEmpty() ? tr("Starting...") : tr("Starting %1...").arg(request.package));
    conn->start();
    emit runningChanged();
}

void ScrcpyManager::onConnectionFinished(ScrcpyConnection *conn)
{
    conn->deleteLater();
    if (conn != m_conn)
        return;

    m_conn = nullptr;
    m_resetTimer.stop();
    setDisplayId(-1);
    setStatus(m_failure.isEmpty() ? tr("No scrcpy session.") : m_failure);
    emit controlAvailableChanged();
    emit sessionEnded();
    emit runningChanged();

    if (m_pending) {
        const Request next = *m_pending;
        m_pending.reset();
        startNow(next);
    }
}

// Android Studio's Run started `package` on the phone's own screen. Move it to the virtual display;
// if that does not work on this phone, start it there instead (which restarts it).
void ScrcpyManager::attach(const QString &package)
{
    if (!m_conn || m_displayId < 0)
        return;
    setPackage(package);
    ScrcpyConnection *conn = m_conn;
    m_mover->move(m_serial, package, m_displayId, [this, conn, package](bool ok, const QString &detail) {
        if (conn != m_conn)
            return;
        qInfo().noquote() << "Move" << package << "to the virtual display:" << (ok ? "done" : "failed") << "-" << detail;
        if (!ok) {
            startFallback(conn, package);
            return;
        }
        // The start below looks like a Run from Android Studio, so the watcher must skip it.
        emit launching(package);
        const auto later = [this, conn](int delayMs, const QByteArray &message) {
            QTimer::singleShot(delayMs, this, [this, conn, message]() {
                if (conn == m_conn)
                    conn->send(message);
            });
        };
        if (m_mover->rootTaskFormat()) {
            // Newer Android: after the move the picture of the display stays black (or shows the
            // display's home screen) until something changes on it. What works is what a user
            // does by hand: Home, then the app again. It is running, so nothing restarts.
            using namespace ControlMessage;
            later(300, key(Down, KeyHome));
            later(350, key(Up, KeyHome));
            later(1000, startApp(package));
            later(1500, resetVideo());
            later(2600, resetVideo());
        } else {
            // Bring the app to the front, and ask for fresh pictures (the encoder only sends a
            // picture when something changes).
            later(250, ControlMessage::startApp(package));
            later(500, ControlMessage::resetVideo());
            later(1000, ControlMessage::startApp(package));
            later(1600, ControlMessage::resetVideo());
        }
    });
}

void ScrcpyManager::startFallback(ScrcpyConnection *conn, const QString &package)
{
    emit launching(package); // this start looks like a Run from Android Studio
    if (conn->controlConnected())
        conn->send(ControlMessage::startApp(QLatin1Char('+') + package));
    else
        m_fallbackPending = true;
}

bool ScrcpyManager::sendControl(const QByteArray &message)
{
    if (!m_conn)
        return false;
    if (ControlMessage::isBackRelease(message))
        m_resetTimer.start();
    return m_conn->send(message);
}

void ScrcpyManager::requestDisplaySize(const QSize &viewSize)
{
    if (!m_conn)
        return;
    m_settings->setWindowSize(viewSize); // the next session opens at this size
    m_conn->send(ControlMessage::resizeDisplay(QSize(viewSize.width(), viewSize.height() + m_crop)));
}

void ScrcpyManager::setStatus(const QString &status)
{
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

void ScrcpyManager::setPackage(const QString &package)
{
    if (package == m_package)
        return;
    m_package = package;
    emit packageChanged();
}

void ScrcpyManager::setDisplayId(int id)
{
    if (id == m_displayId)
        return;
    m_displayId = id;
    emit displayIdChanged();
}

void ScrcpyManager::setCrop(int px)
{
    if (px == m_crop)
        return;
    m_crop = px;
    emit cropBottomChanged();
}
