#pragma once

#include <QObject>
#include <QString>

class AdbClient;
class ScrcpyManager;

// Back, Home and "open app" buttons for the app shown in the scrcpy window.
// They are sent to the session's virtual display, not to the phone's own screen.
class SessionControls : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    SessionControls(AdbClient *adb, ScrcpyManager *scrcpy, QObject *parent = nullptr);

    // True while a scrcpy session with a known virtual display is running.
    bool available() const;
    QString status() const { return m_status; }

    Q_INVOKABLE void back();
    Q_INVOKABLE void home();
    // Starts the tested app on the virtual display again (for example after Home).
    Q_INVOKABLE void openApp();

signals:
    // Emitted just before "Open app" starts the app, so the launch it causes can be ignored.
    void openingApp(const QString &package);
    void availableChanged();
    void statusChanged();

private:
    void sendKey(const QString &keycode, const QString &label);
    void report(const QString &label, bool ok, const QString &error);
    void setStatus(const QString &status);

    AdbClient *m_adb;
    ScrcpyManager *m_scrcpy;
    QString m_status;
};
