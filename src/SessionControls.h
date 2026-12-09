#pragma once

#include <QObject>
#include <QString>

class AdbClient;
class ScrcpyManager;

// Back, Home and "open app" buttons for the app shown in the session.
// In the own viewer they go through the control connection; with the scrcpy program they
// are sent with adb to the session's virtual display, not to the phone's own screen.
class SessionControls : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    // There is a test app to reopen (a screen-only session has none).
    Q_PROPERTY(bool canOpenApp READ canOpenApp NOTIFY availableChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    SessionControls(AdbClient *adb, ScrcpyManager *scrcpy, QObject *parent = nullptr);

    // True while a session is running and its display can be controlled.
    bool available() const;
    bool canOpenApp() const;
    QString status() const { return m_status; }

    Q_INVOKABLE void back();
    Q_INVOKABLE void home();
    // Starts the tested app on the virtual display again (for example after Home).
    Q_INVOKABLE void openApp();
    // Own viewer: starts any app of the phone on the virtual display.
    Q_INVOKABLE void startApp(const QString &package);

signals:
    // Emitted just before "Open app" starts the app, so the launch it causes can be ignored.
    void openingApp(const QString &package);
    void availableChanged();
    void statusChanged();

private:
    void sendKey(const QString &keycode, const QString &label);
    void sendViewerKey(quint32 androidKeyCode);
    void report(const QString &label, bool ok, const QString &error);
    void setStatus(const QString &status);

    AdbClient *m_adb;
    ScrcpyManager *m_scrcpy;
    QString m_status;
};
