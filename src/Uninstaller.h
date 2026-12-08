#pragma once

#include <QObject>
#include <QString>

class AdbClient;
class DeviceManager;

// Uninstalls an app from the selected device.
class Uninstaller : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    Uninstaller(AdbClient *adb, DeviceManager *devices, QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    QString status() const { return m_status; }

    // Runs "adb -s <selected serial> uninstall <package>".
    Q_INVOKABLE void uninstall(const QString &package);

signals:
    // Emitted before the command runs, so a scrcpy window showing the app can be closed.
    void aboutToUninstall(const QString &package);
    void uninstalled(const QString &package);
    void busyChanged();
    void statusChanged();

private:
    void setBusy(bool busy);
    void setStatus(const QString &status);

    AdbClient *m_adb;
    DeviceManager *m_devices;
    bool m_busy = false;
    QString m_status;
};
