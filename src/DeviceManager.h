#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>

class AdbClient;
class QProcess;

struct DeviceInfo {
    QString serial;
    QString state;     // "device", "unauthorized", "offline", "no permissions", ...
    QString model;     // may be empty
    QString transport; // "usb" or "network"

    bool usable() const { return state == QLatin1String("device"); }
};

// Tracks connected adb devices and keeps one of them selected.
class DeviceManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QString selectedSerial READ selectedSerial NOTIFY selectedSerialChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit DeviceManager(AdbClient *adb, QObject *parent = nullptr);
    ~DeviceManager() override;

    // Starts watching for device changes.
    void start();

    QVariantList devices() const;
    QString selectedSerial() const { return m_selected; }
    QString status() const { return m_status; }

    Q_INVOKABLE void selectDevice(const QString &serial);
    Q_INVOKABLE void refresh();

    // Parses the output of "adb devices -l".
    static QList<DeviceInfo> parseDevices(const QString &output);

    // After wireless pairing adb lists one phone twice: as "ip:port" and as
    // "adb-<serial>-<id>._adb-tls-connect._tcp" (or next to its USB entry). This drops the long
    // name when the same phone is listed another way, and keeps it when it is the only entry.
    static QList<DeviceInfo> withoutDuplicates(const QList<DeviceInfo> &devices);

signals:
    void devicesChanged();
    void selectedSerialChanged();
    void statusChanged();

private:
    void startTracking();
    void stopTracking();
    void applyDevices(const QList<DeviceInfo> &devices);
    void recomputeStatus();

    AdbClient *m_adb;
    QProcess *m_track = nullptr;
    QTimer m_debounce;
    QTimer m_restart;
    QList<DeviceInfo> m_devices;
    QString m_selected;
    QString m_status = QStringLiteral("Looking for devices...");
    QString m_adbError;
    bool m_refreshing = false;
    bool m_refreshAgain = false;
};
