#include "LaunchWatcher.h"

#include "AdbClient.h"

#include <QProcess>
#include <QRegularExpression>
#include <QTime>
#include <QDebug>

namespace {
// "logcat -T 1" replays one old line when it starts; lines in this window are skipped.
constexpr int kStartupSkipMs = 1000;
// The same launch can be logged more than once; repeats inside this window are dropped.
constexpr qint64 kCooldownMs = 1500;
// Android Studio starts apps through "adb shell", which runs as uid 2000.
constexpr int kShellUid = 2000;
} // namespace

LaunchWatcher::LaunchWatcher(AdbClient *adb, QObject *parent)
    : QObject(parent), m_adb(adb)
{
    m_clock.start();
    m_restart.setSingleShot(true);
    m_restart.setInterval(2000);
    connect(&m_restart, &QTimer::timeout, this, [this]() {
        if (!m_serial.isEmpty())
            startLogcat();
    });
}

LaunchWatcher::~LaunchWatcher()
{
    stopLogcat();
}

void LaunchWatcher::setSerial(const QString &serial)
{
    if (serial == m_serial)
        return;
    m_serial = serial;
    m_restart.stop();
    stopLogcat();
    if (!m_serial.isEmpty())
        startLogcat();
}

void LaunchWatcher::ignoreNextLaunch(const QString &package, int timeoutMs)
{
    m_ignoreUntil.insert(package, m_clock.elapsed() + timeoutMs);
}

void LaunchWatcher::startLogcat()
{
    stopLogcat();
    m_buffer.clear();
    m_procStarted.start();

    auto *proc = new QProcess(this);
    m_proc = proc;

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
        m_buffer += proc->readAllStandardOutput();
        int newline;
        while ((newline = m_buffer.indexOf('\n')) >= 0) {
            const QString line = QString::fromUtf8(m_buffer.left(newline)).trimmed();
            m_buffer.remove(0, newline + 1);
            if (m_procStarted.elapsed() >= kStartupSkipMs)
                handleLine(line);
        }
    });
    connect(proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            m_restart.start();
    });
    connect(proc, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        m_restart.start();
    });

    proc->start(m_adb->adbPath(),
                {QStringLiteral("-s"), m_serial, QStringLiteral("logcat"),
                 QStringLiteral("-v"), QStringLiteral("brief"), QStringLiteral("-T"),
                 QStringLiteral("1"), QStringLiteral("ActivityTaskManager:I"),
                 QStringLiteral("*:S")});
}

void LaunchWatcher::stopLogcat()
{
    if (!m_proc)
        return;
    m_proc->disconnect(this);
    m_proc->kill();
    m_proc->waitForFinished(500);
    m_proc->deleteLater();
    m_proc = nullptr;
}

std::optional<LaunchEvent> LaunchWatcher::parseLine(const QString &line)
{
    static const QRegularExpression start(
        QStringLiteral(R"(START u\d+ \{([^}]*)\}.* from uid (\d+))"));
    static const QRegularExpression component(
        QStringLiteral(R"(\bcmp=([\w.$]+)/([\w.$]+))"));

    const auto m = start.match(line);
    if (!m.hasMatch())
        return std::nullopt;

    const QString intent = m.captured(1);
    if (m.captured(2).toInt() != kShellUid)
        return std::nullopt;
    // Android Studio starts the launcher activity (MAIN + LAUNCHER). "flutter run" starts the
    // activity with the action RUN and no category.
    const bool launcherStart = intent.contains(QLatin1String("act=android.intent.action.MAIN"))
        && intent.contains(QLatin1String("cat=[android.intent.category.LAUNCHER]"));
    const bool flutterStart = intent.contains(QLatin1String("act=android.intent.action.RUN"));
    if (!launcherStart && !flutterStart)
        return std::nullopt;

    const auto c = component.match(intent);
    if (!c.hasMatch())
        return std::nullopt;

    return LaunchEvent{c.captured(1), c.captured(2)};
}

void LaunchWatcher::handleLine(const QString &line)
{
    const auto event = parseLine(line);
    if (!event)
        return;

    const qint64 now = m_clock.elapsed();

    // The launch our own scrcpy start causes is swallowed, once.
    auto ignore = m_ignoreUntil.find(event->package);
    if (ignore != m_ignoreUntil.end()) {
        const bool active = now < ignore.value();
        m_ignoreUntil.erase(ignore);
        if (active) {
            m_lastSeen.insert(event->package, now);
            return;
        }
    }

    // Drop repeats of the same launch.
    const auto seen = m_lastSeen.constFind(event->package);
    if (seen != m_lastSeen.constEnd() && now - seen.value() < kCooldownMs)
        return;
    m_lastSeen.insert(event->package, now);

    verifyAndEmit(*event);
}

void LaunchWatcher::verifyAndEmit(const LaunchEvent &event)
{
    // Only user-installed apps count, so a system app (Settings, ...) is never pulled in.
    const QString serial = m_serial;
    m_adb->runOn(serial,
                 {QStringLiteral("shell"), QStringLiteral("pm"), QStringLiteral("list"),
                  QStringLiteral("packages"), QStringLiteral("-3")},
                 this, [this, event, serial](const AdbClient::Result &r) {
                     if (serial != m_serial || !r.ok())
                         return;

                     const QString wanted = QStringLiteral("package:") + event.package;
                     bool thirdParty = false;
                     const QStringList lines = r.out.split(QLatin1Char('\n'));
                     for (const QString &l : lines) {
                         if (l.trimmed() == wanted) {
                             thirdParty = true;
                             break;
                         }
                     }
                     if (!thirdParty)
                         return;

                     m_lastLaunch = event.package + QStringLiteral(" at ")
                                    + QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));
                     qInfo().noquote() << "Launch detected:" << event.package << event.activity;
                     emit lastLaunchChanged();
                     emit launchDetected(event.package, event.activity);
                 });
}
