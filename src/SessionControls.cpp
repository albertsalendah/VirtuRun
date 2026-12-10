#include "SessionControls.h"

#include "AdbClient.h"
#include "ControlMessages.h"
#include "ScrcpyManager.h"

#include <QDebug>

SessionControls::SessionControls(AdbClient *adb, ScrcpyManager *scrcpy, QObject *parent)
    : QObject(parent), m_adb(adb), m_scrcpy(scrcpy)
{
    connect(scrcpy, &ScrcpyManager::runningChanged, this, &SessionControls::availableChanged);
    connect(scrcpy, &ScrcpyManager::displayIdChanged, this, &SessionControls::availableChanged);
    connect(scrcpy, &ScrcpyManager::controlAvailableChanged, this, &SessionControls::availableChanged);
    connect(scrcpy, &ScrcpyManager::packageChanged, this, &SessionControls::availableChanged);
}

bool SessionControls::available() const
{
    if (!m_scrcpy->running())
        return false;
    return m_scrcpy->viewerActive() ? m_scrcpy->controlAvailable() : m_scrcpy->displayId() >= 0;
}

bool SessionControls::canOpenApp() const
{
    return available() && !m_scrcpy->package().isEmpty();
}

void SessionControls::back()
{
    if (m_scrcpy->viewerActive())
        sendViewerKey(ControlMessage::KeyBack);
    else
        sendKey(QStringLiteral("KEYCODE_BACK"), tr("Back"));
}

void SessionControls::home()
{
    if (m_scrcpy->viewerActive())
        sendViewerKey(ControlMessage::KeyHome);
    else
        sendKey(QStringLiteral("KEYCODE_HOME"), tr("Home"));
}

void SessionControls::sendViewerKey(quint32 androidKeyCode)
{
    if (!available())
        return;
    m_scrcpy->sendControl(ControlMessage::key(ControlMessage::Down, androidKeyCode));
    m_scrcpy->sendControl(ControlMessage::key(ControlMessage::Up, androidKeyCode));
}

void SessionControls::sendKey(const QString &keycode, const QString &label)
{
    if (!available())
        return;

    // "input -d <id>" sends the key to that display only.
    m_adb->runOn(m_scrcpy->serial(),
                 {QStringLiteral("shell"), QStringLiteral("input"), QStringLiteral("-d"),
                  QString::number(m_scrcpy->displayId()), QStringLiteral("keyevent"), keycode},
                 this, [this, label](const AdbClient::Result &r) {
                     report(label, r.ok() && r.err.trimmed().isEmpty(),
                            (r.out + QLatin1Char('\n') + r.err).trimmed());
                 });
}

void SessionControls::startApp(const QString &package)
{
    if (package.isEmpty() || !available() || !m_scrcpy->viewerActive())
        return;
    // This start looks like a Run from Android Studio, so the watcher must skip it.
    emit openingApp(package);
    if (m_scrcpy->sendControl(ControlMessage::startApp(package)))
        setStatus(QString());
    else
        report(tr("Start app"), false, tr("The phone is not connected."));
}

void SessionControls::openApp()
{
    if (!canOpenApp())
        return;

    const QString package = m_scrcpy->package();

    // This start looks like a Run from Android Studio, so the watcher must skip it.
    emit openingApp(package);

    if (m_scrcpy->viewerActive()) {
        // Without the "+" prefix the server starts the app, or brings it to the front.
        if (!m_scrcpy->sendControl(ControlMessage::startApp(package)))
            report(tr("Open app"), false, tr("The phone is not connected."));
        else
            setStatus(QString());
        return;
    }

    // Start the exact activity Android Studio launched. A package-only intent
    // ("-p") fails on launcher activities that lack the DEFAULT category.
    const QString activity = m_scrcpy->activity();
    const QStringList target = activity.isEmpty()
        ? QStringList{QStringLiteral("-p"), package}
        : QStringList{QStringLiteral("-n"), package + QLatin1Char('/') + activity};

    QStringList args{QStringLiteral("shell"), QStringLiteral("am"), QStringLiteral("start"),
                     QStringLiteral("--display"), QString::number(m_scrcpy->displayId()),
                     QStringLiteral("-a"), QStringLiteral("android.intent.action.MAIN"),
                     QStringLiteral("-c"), QStringLiteral("android.intent.category.LAUNCHER")};
    args += target;

    m_adb->runOn(m_scrcpy->serial(), args,
                 this, [this](const AdbClient::Result &r) {
                     const QString output = (r.out + QLatin1Char('\n') + r.err).trimmed();
                     const bool failed = !r.ok() || output.contains(QLatin1String("Error"))
                                         || output.contains(QLatin1String("Exception"));
                     report(tr("Open app"), !failed, output);
                 });
}

void SessionControls::report(const QString &label, bool ok, const QString &error)
{
    if (ok) {
        setStatus(QString());
        return;
    }
    // Show every output line (adb often puts the real error after the first line).
    QStringList lines;
    const QStringList raw = error.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : raw)
        lines.append(line.trimmed());
    QString reason = lines.join(QStringLiteral(" | "));
    if (reason.size() > 400)
        reason = reason.left(400) + QStringLiteral("...");

    qWarning().noquote() << label << "failed:" << (reason.isEmpty() ? QStringLiteral("(no output)") : reason);
    setStatus(tr("%1 failed: %2").arg(label, reason.isEmpty() ? tr("unknown error") : reason));
}

void SessionControls::setStatus(const QString &status)
{
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}
