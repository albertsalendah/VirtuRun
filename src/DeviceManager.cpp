#include "DeviceManager.h"

#include "AdbClient.h"

#include <QProcess>
#include <QRegularExpression>
#include <QVariantMap>

DeviceManager::DeviceManager(AdbClient *adb, QObject *parent)
    : QObject(parent), m_adb(adb)
{
    // "adb track-devices" is only used as a change signal. Several events in
    // quick succession collapse into one refresh.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(150);
    connect(&m_debounce, &QTimer::timeout, this, &DeviceManager::refresh);

    // If adb exits (for example after "adb kill-server"), start it again.
    m_restart.setSingleShot(true);
    m_restart.setInterval(3000);
    connect(&m_restart, &QTimer::timeout, this, &DeviceManager::startTracking);
}

DeviceManager::~DeviceManager()
{
    stopTracking();
}

void DeviceManager::start()
{
    startTracking();
}

void DeviceManager::startTracking()
{
    stopTracking();

    auto *proc = new QProcess(this);
    m_track = proc;

    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
        proc->readAllStandardOutput(); // discard; any output means "something changed"
        m_debounce.start();
    });
    connect(proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            m_restart.start();
    });
    connect(proc, &QProcess::finished, this, [this](int, QProcess::ExitStatus) {
        m_restart.start();
    });

    proc->start(m_adb->adbPath(), {QStringLiteral("track-devices")});
    refresh();
}

void DeviceManager::stopTracking()
{
    if (!m_track)
        return;
    m_track->disconnect(this);
    m_track->kill();
    m_track->waitForFinished(500);
    m_track->deleteLater();
    m_track = nullptr;
}

void DeviceManager::refresh()
{
    // Only one "adb devices" at a time; remember if another was requested meanwhile.
    if (m_refreshing) {
        m_refreshAgain = true;
        return;
    }
    m_refreshing = true;

    m_adb->run({QStringLiteral("devices"), QStringLiteral("-l")}, this,
               [this](const AdbClient::Result &r) {
                   m_refreshing = false;
                   if (!r.started) {
                       m_adbError = tr("adb not found (%1). Install it or set its path.")
                                        .arg(m_adb->adbPath());
                       m_devices.clear();
                       m_selected.clear();
                       emit devicesChanged();
                       emit selectedSerialChanged();
                       recomputeStatus();
                   } else {
                       applyDevices(parseDevices(r.out));
                   }
                   if (m_refreshAgain) {
                       m_refreshAgain = false;
                       refresh();
                   }
               });
}

QList<DeviceInfo> DeviceManager::parseDevices(const QString &output)
{
    static const QRegularExpression keyValue(QStringLiteral(R"(\b(usb|model):(\S+))"));

    QList<DeviceInfo> result;
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &raw : lines) {
        // simplified() turns tabs and runs of spaces into single spaces.
        const QString line = raw.simplified();
        if (line.isEmpty() || line.startsWith(QLatin1Char('*'))
            || line.startsWith(QLatin1String("List of devices")))
            continue;

        const int space = line.indexOf(QLatin1Char(' '));
        if (space < 0)
            continue;

        DeviceInfo d;
        d.serial = line.left(space);
        const QString rest = line.mid(space + 1);

        // On Linux the state can be "no permissions (...)", which contains spaces.
        if (rest.startsWith(QLatin1String("no permissions")))
            d.state = QStringLiteral("no permissions");
        else
            d.state = rest.section(QLatin1Char(' '), 0, 0);

        d.transport = QStringLiteral("network");
        auto it = keyValue.globalMatch(rest);
        while (it.hasNext()) {
            const auto m = it.next();
            if (m.captured(1) == QLatin1String("usb"))
                d.transport = QStringLiteral("usb");
            else
                d.model = m.captured(2);
        }
        result.append(d);
    }
    return result;
}

QList<DeviceInfo> DeviceManager::withoutDuplicates(const QList<DeviceInfo> &devices)
{
    const QString mdnsSuffix = QStringLiteral("._adb-tls-connect._tcp");
    const auto isMdns = [&mdnsSuffix](const DeviceInfo &d) { return d.serial.endsWith(mdnsSuffix); };

    QList<bool> hidden(devices.size(), false);

    // 1. The same phone is listed by its own serial (USB): the long name holds that serial,
    //    "adb-<serial>-<random id>._adb-tls-connect._tcp".
    for (int i = 0; i < devices.size(); ++i) {
        if (!isMdns(devices[i]))
            continue;
        QString inner = devices[i].serial.chopped(mdnsSuffix.size());
        if (inner.startsWith(QLatin1String("adb-")))
            inner.remove(0, 4);
        const int dash = inner.lastIndexOf(QLatin1Char('-'));
        const QString phone = dash > 0 ? inner.left(dash) : inner;
        for (int j = 0; j < devices.size(); ++j) {
            if (j != i && !isMdns(devices[j]) && devices[j].serial == phone && devices[j].usable())
                hidden[i] = true;
        }
    }

    // 2. The same phone is listed as "ip:port" (same model): each such entry covers one long name,
    //    so two phones of one model are not both hidden by a single entry.
    for (int j = 0; j < devices.size(); ++j) {
        const DeviceInfo &d = devices[j];
        if (isMdns(d) || d.transport != QLatin1String("network") || !d.usable() || d.model.isEmpty())
            continue;
        for (int i = 0; i < devices.size(); ++i) {
            if (isMdns(devices[i]) && !hidden[i] && devices[i].model == d.model) {
                hidden[i] = true;
                break;
            }
        }
    }

    QList<DeviceInfo> result;
    for (int i = 0; i < devices.size(); ++i) {
        if (!hidden[i])
            result.append(devices[i]);
    }
    return result;
}

void DeviceManager::applyDevices(const QList<DeviceInfo> &devices)
{
    m_adbError.clear();
    m_devices = withoutDuplicates(devices);
    const QString previous = m_selected;

    // Keep the current selection while that device is still usable.
    bool keep = false;
    for (const DeviceInfo &d : m_devices) {
        if (d.serial == m_selected && d.usable())
            keep = true;
    }

    if (!keep) {
        m_selected.clear();
        // Prefer a usable USB device, then any usable device. Unauthorized or
        // offline entries (like a stale Wi-Fi one) are never selected.
        for (const DeviceInfo &d : m_devices) {
            if (d.usable() && d.transport == QLatin1String("usb")) {
                m_selected = d.serial;
                break;
            }
        }
        if (m_selected.isEmpty()) {
            for (const DeviceInfo &d : m_devices) {
                if (d.usable()) {
                    m_selected = d.serial;
                    break;
                }
            }
        }
    }

    emit devicesChanged();
    if (m_selected != previous)
        emit selectedSerialChanged();
    recomputeStatus();
}

void DeviceManager::selectDevice(const QString &serial)
{
    for (const DeviceInfo &d : m_devices) {
        if (d.serial == serial && d.usable()) {
            if (m_selected != serial) {
                m_selected = serial;
                emit selectedSerialChanged();
                recomputeStatus();
            }
            return;
        }
    }
}

QVariantList DeviceManager::devices() const
{
    QVariantList list;
    for (const DeviceInfo &d : m_devices) {
        list.append(QVariantMap{
            {QStringLiteral("serial"), d.serial},
            {QStringLiteral("state"), d.state},
            {QStringLiteral("model"), d.model},
            {QStringLiteral("transport"), d.transport},
            {QStringLiteral("usable"), d.usable()},
        });
    }
    return list;
}

void DeviceManager::recomputeStatus()
{
    QString status;
    if (!m_adbError.isEmpty()) {
        status = m_adbError;
    } else if (m_devices.isEmpty()) {
        status = tr("No device found. Connect the phone over USB and enable USB debugging.");
    } else if (m_selected.isEmpty()) {
        bool unauthorized = false;
        bool noPermission = false;
        for (const DeviceInfo &d : m_devices) {
            unauthorized |= d.state == QLatin1String("unauthorized");
            noPermission |= d.state == QLatin1String("no permissions");
        }
        if (unauthorized)
            status = tr("Device unauthorized. Accept the USB debugging prompt on the phone.");
        else if (noPermission)
            status = tr("No permission to access the device. Check your udev rules.");
        else
            status = tr("No usable device. It may be offline.");
    } else {
        QString label = m_selected;
        for (const DeviceInfo &d : m_devices) {
            if (d.serial == m_selected && !d.model.isEmpty())
                label = d.model + QStringLiteral(" (") + m_selected + QLatin1Char(')');
        }
        status = tr("Using %1").arg(label);
    }

    if (status != m_status) {
        m_status = status;
        emit statusChanged();
    }
}
