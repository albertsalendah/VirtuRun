#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>

class AdbClient;
class DeviceManager;

// The apps of the selected phone, for the viewer's "Apps" button. The list comes from the
// scrcpy server's own list mode, which prints name and package of every launchable app.
class AppLister : public QObject
{
    Q_OBJECT
    // The apps that match `filter`: [{name, package, system}], the phone's own apps first.
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    struct App {
        QString name;
        QString package;
        bool system = false;
    };

    AppLister(AdbClient *adb, DeviceManager *devices, QObject *parent = nullptr);

    QVariantList apps() const;
    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    bool loading() const { return m_loading; }
    QString error() const { return m_error; }

    // Loads the list once per phone; later calls do nothing.
    Q_INVOKABLE void load();
    // Loads it again.
    Q_INVOKABLE void refresh();

    // Parses the server's "List of apps:" output. Sorted: the phone's own apps first, then
    // system apps, each by name.
    static QList<App> parse(const QString &output);

signals:
    void appsChanged();
    void filterChanged();
    void loadingChanged();
    void errorChanged();

private:
    void fetch(const QString &serial);
    void finish(const QString &serial, const QString &error, const QList<App> &apps);
    void setLoading(bool loading);
    void setError(const QString &error);

    AdbClient *m_adb;
    DeviceManager *m_devices;
    QList<App> m_all;
    QString m_loadedSerial;
    QString m_filter;
    QString m_error;
    bool m_loading = false;
};
