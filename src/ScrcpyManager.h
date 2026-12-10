#pragma once

#include <QByteArray>
#include <QHash>
#include <QImage>
#include <QObject>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <optional>

class AdbClient;
class AppSettings;
class DisplayMover;
class QProcess;
class ScrcpyConnection;

// Shows one app on a virtual display of the phone. Two ways, chosen by the "own viewer"
// setting when a session starts:
//  - own viewer: VirtuRun's ScrcpyConnection; pictures come out of frame() and input goes
//    in through sendControl() (the window is a VideoItem wired up in main.cpp).
//  - scrcpy program: a window of the scrcpy program.
// Starting while a session is open restarts it, reusing the window size of the previous session.
class ScrcpyManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    // True while a session runs in the own viewer (not in a scrcpy program window).
    Q_PROPERTY(bool viewerActive READ viewerActive NOTIFY runningChanged)
    // Rows cut off the bottom of every picture (the navigation bar) in the current own-viewer session.
    Q_PROPERTY(int cropBottom READ cropBottom NOTIFY cropBottomChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    ScrcpyManager(AppSettings *settings, AdbClient *adb, QObject *parent = nullptr);
    ~ScrcpyManager() override;

    bool running() const { return m_proc != nullptr || m_conn != nullptr; }
    bool viewerActive() const { return m_conn != nullptr; }
    int cropBottom() const { return m_crop; }
    QString status() const { return m_status; }
    // The app of the current (or last) session; empty for a screen-only session.
    QString package() const { return m_package; }
    // Serial the current session runs on, and its virtual display (-1 if unknown;
    // only known in scrcpy program mode).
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

    // Own viewer: the control connection is up and messages can be sent.
    bool controlAvailable() const;

    // Shows `package` on a virtual display of the phone.
    Q_INVOKABLE void start(const QString &serial, const QString &package);
    // Shows the virtual display's home screen, without starting an app (package() is empty then).
    Q_INVOKABLE void startScreen(const QString &serial);
    Q_INVOKABLE void stop();

    // The scrcpy server file, unpacked from the program into the cache folder (adb can only
    // push a real file). Empty if that failed.
    static QString prepareServerFile();

    // Own viewer: sends a control message (see ControlMessages.h). False if there is no session.
    bool sendControl(const QByteArray &message);
    // Own viewer: the view has this size now. It is remembered for the next start and the
    // phone's display follows.
    void requestDisplaySize(const QSize &viewSize);

    static QStringList buildArgs(const QString &serial, const QString &package,
                                 const QSize &size, int dpi);

signals:
    // Emitted just before the app is started, so the launch it causes can be ignored.
    void launching(const QString &package);
    void runningChanged();
    void displayIdChanged();
    void statusChanged();
    // The app of the session changed (for example Run was pressed during a screen-only session).
    void packageChanged();

    // Own viewer:
    // A session is about to start: the window should take the shape of the phone.
    void viewerStarting();
    // The first picture of the session arrived.
    void viewerShown();
    void frame(const QImage &image);
    // The session is over: the picture is stale.
    void sessionEnded();
    void controlAvailableChanged();
    void cropBottomChanged();

private:
    struct Request {
        QString serial;
        QString package;
    };

    void begin(const Request &request);
    void startNow(const Request &request);
    void startProgram(const Request &request);
    void startOwn(const Request &request);
    void onConnectionFinished(ScrcpyConnection *conn);
    void attach(const QString &package);
    void startFallback(ScrcpyConnection *conn, const QString &package);
    void handleOutput(const QString &line);
    void saveSize();
    void setStatus(const QString &status);
    void setPackage(const QString &package);
    void setDisplayId(int id);
    void setCrop(int px);

    AppSettings *m_settings;
    DisplayMover *m_mover;
    QProcess *m_proc = nullptr;
    ScrcpyConnection *m_conn = nullptr;
    QTimer m_killTimer;
    QTimer m_resetTimer; // own viewer: asks for a fresh picture after Back
    std::optional<Request> m_pending;
    QString m_package;
    QString m_serial;
    QHash<QString, QString> m_activities;
    int m_displayId = -1;
    int m_crop = 0;
    bool m_gotFrame = false;
    bool m_attachMode = false;      // the app is moved to the display, not started there
    bool m_fallbackPending = false; // start the app (with a restart) as soon as control is up
    QString m_failure; // why the own-viewer session failed, if it did
    QSize m_lastSize;
    QByteArray m_buffer;
    QStringList m_tail; // last output lines, for error messages
    QString m_status = QStringLiteral("No scrcpy session.");
};
