#pragma once

#include <QHash>
#include <QObject>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <optional>

class AppSettings;
class QProcess;

// Runs scrcpy on a virtual display for one app. Starting while a session is
// open restarts it, reusing the window size of the previous session.
class ScrcpyManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit ScrcpyManager(AppSettings *settings, QObject *parent = nullptr);
    ~ScrcpyManager() override;

    bool running() const { return m_proc != nullptr; }
    QString status() const { return m_status; }
    // The app of the current (or last) session.
    QString package() const { return m_package; }
    // Serial the current session runs on, and its virtual display (-1 if unknown).
    QString serial() const { return m_serial; }

    // Remembers which activity Android Studio launched for a package, so the
    // app can be started on the virtual display again later.
    void rememberActivity(const QString &package, const QString &activity)
    {
        m_activities.insert(package, activity);
    }
    // Activity of the current session's package, or empty if unknown.
    QString activity() const { return m_activities.value(m_package); }
    int displayId() const { return m_displayId; }

    Q_INVOKABLE void start(const QString &serial, const QString &package);
    Q_INVOKABLE void stop();

    static QStringList buildArgs(const QString &serial, const QString &package,
                                 const QSize &size, int dpi);

signals:
    // Emitted just before scrcpy starts the app, so the launch it causes can be ignored.
    void launching(const QString &package);
    void runningChanged();
    void displayIdChanged();
    void statusChanged();

private:
    struct Request {
        QString serial;
        QString package;
    };

    void startNow(const Request &request);
    void handleOutput(const QString &line);
    void saveSize();
    void setStatus(const QString &status);
    void setDisplayId(int id);

    AppSettings *m_settings;
    QProcess *m_proc = nullptr;
    QTimer m_killTimer;
    std::optional<Request> m_pending;
    QString m_package;
    QString m_serial;
    QHash<QString, QString> m_activities;
    int m_displayId = -1;
    QSize m_lastSize;
    QByteArray m_buffer;
    QStringList m_tail; // last output lines, for error messages
    QString m_status = QStringLiteral("No scrcpy session.");
};
