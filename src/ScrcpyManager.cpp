#include "ScrcpyManager.h"

#include "AppSettings.h"

#include <QProcess>
#include <QRegularExpression>

namespace {
constexpr int kStopTimeoutMs = 3000;
} // namespace

ScrcpyManager::ScrcpyManager(AppSettings *settings, QObject *parent)
    : QObject(parent), m_settings(settings)
{
    // If scrcpy ignores the polite stop request, kill it.
    m_killTimer.setSingleShot(true);
    m_killTimer.setInterval(kStopTimeoutMs);
    connect(&m_killTimer, &QTimer::timeout, this, [this]() {
        if (m_proc)
            m_proc->kill();
    });
}

ScrcpyManager::~ScrcpyManager()
{
    if (m_proc) {
        m_proc->disconnect(this);
        m_proc->kill();
        m_proc->waitForFinished(500);
    }
}

QStringList ScrcpyManager::buildArgs(const QString &serial, const QString &package,
                                     const QSize &size, int dpi)
{
    return {
        QStringLiteral("-s"), serial,
        QStringLiteral("--new-display=%1x%2/%3").arg(size.width()).arg(size.height()).arg(dpi),
        QStringLiteral("-x"), // resize the virtual display with the window
        QStringLiteral("--window-title=") + package,
        QStringLiteral("--start-app=+") + package, // "+" force-stops the app first
    };
}

void ScrcpyManager::start(const QString &serial, const QString &package)
{
    if (serial.isEmpty() || package.isEmpty())
        return;

    // Restart: stop the open session first, then start the new one when it ends.
    if (m_proc) {
        m_pending = Request{serial, package};
        stop();
        return;
    }
    startNow({serial, package});
}

void ScrcpyManager::stop()
{
    if (!m_proc)
        return;
    m_proc->terminate();
    m_killTimer.start();
}

void ScrcpyManager::startNow(const Request &request)
{
    const QString scrcpyPath = m_settings->scrcpyPath();
    const QSize size = m_settings->windowSize();
    const int dpi = m_settings->dpi();

    m_package = request.package;
    m_serial = request.serial;
    setDisplayId(-1);
    m_lastSize = QSize();
    m_buffer.clear();
    m_tail.clear();

    emit launching(request.package);

    auto *proc = new QProcess(this);
    m_proc = proc;
    proc->setProcessChannelMode(QProcess::MergedChannels);

    connect(proc, &QProcess::started, this, [this]() {
        setStatus(tr("Showing %1 in scrcpy.").arg(m_package));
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

    setStatus(tr("Starting scrcpy for %1...").arg(request.package));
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

void ScrcpyManager::setStatus(const QString &status)
{
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}

void ScrcpyManager::setDisplayId(int id)
{
    if (id == m_displayId)
        return;
    m_displayId = id;
    emit displayIdChanged();
}
