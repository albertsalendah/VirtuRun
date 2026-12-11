#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

#include <optional>

class AdbClient;
class QProcess;

struct LaunchEvent {
    QString package;
    QString activity;
};

// Watches the selected device's activity-start log and reports apps that were
// launched the way Android Studio's Run or "flutter run" does it.
class LaunchWatcher : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString lastLaunch READ lastLaunch NOTIFY lastLaunchChanged)

public:
    explicit LaunchWatcher(AdbClient *adb, QObject *parent = nullptr);
    ~LaunchWatcher() override;

    // Device to watch; an empty serial stops watching.
    void setSerial(const QString &serial);

    // Swallows the next launch of `package` (the one our own scrcpy start causes).
    void ignoreNextLaunch(const QString &package, int timeoutMs = 10000);

    QString lastLaunch() const { return m_lastLaunch; }

    // Parses one "ActivityTaskManager" log line. Returns a value only for a start issued by
    // the adb shell (uid 2000): MAIN/LAUNCHER (Android Studio) or RUN (flutter run).
    static std::optional<LaunchEvent> parseLine(const QString &line);

signals:
    void launchDetected(const QString &package, const QString &activity);
    void lastLaunchChanged();

private:
    void startLogcat();
    void stopLogcat();
    void handleLine(const QString &line);
    void verifyAndEmit(const LaunchEvent &event);

    AdbClient *m_adb;
    QString m_serial;
    QProcess *m_proc = nullptr;
    QByteArray m_buffer;
    QElapsedTimer m_clock;       // runs from construction
    QElapsedTimer m_procStarted; // restarted with each logcat process
    QTimer m_restart;
    QHash<QString, qint64> m_lastSeen;    // package -> time of last accepted launch
    QHash<QString, qint64> m_ignoreUntil; // package -> deadline for ignoreNextLaunch
    QString m_lastLaunch;
};
