#include "AppLister.h"

#include "AdbClient.h"
#include "DeviceManager.h"
#include "ScrcpyConnection.h"
#include "ScrcpyManager.h"

#include <QVariantMap>

#include <algorithm>

namespace {
// Not the session's file name: a running session may be using that one.
const QString kRemoteJar = QStringLiteral("/data/local/tmp/virturun-list.jar");
constexpr int kPushTimeoutMs = 30000;
constexpr int kListTimeoutMs = 60000; // the server says "this may take some time"
constexpr int kNameColumn = 30;       // the server pads names to this width

QString lastLine(const AdbClient::Result &r)
{
    if (!r.started)
        return AppLister::tr("adb could not be started.");
    return (r.out + QLatin1Char('\n') + r.err).trimmed().section(QLatin1Char('\n'), -1).trimmed();
}

bool looksLikePackage(const QString &s)
{
    return !s.isEmpty() && s.contains(QLatin1Char('.')) && !s.contains(QLatin1Char(' '));
}
} // namespace

AppLister::AppLister(AdbClient *adb, DeviceManager *devices, QObject *parent)
    : QObject(parent), m_adb(adb), m_devices(devices)
{
}

QVariantList AppLister::apps() const
{
    QVariantList list;
    for (const App &a : m_all) {
        if (!m_filter.isEmpty()
            && !a.name.contains(m_filter, Qt::CaseInsensitive)
            && !a.package.contains(m_filter, Qt::CaseInsensitive))
            continue;
        list.append(QVariantMap{
            {QStringLiteral("name"), a.name},
            {QStringLiteral("package"), a.package},
            {QStringLiteral("system"), a.system},
        });
    }
    return list;
}

void AppLister::setFilter(const QString &filter)
{
    const QString value = filter.trimmed();
    if (value == m_filter)
        return;
    m_filter = value;
    emit filterChanged();
    emit appsChanged();
}

void AppLister::load()
{
    if (m_loading)
        return;
    const QString serial = m_devices->selectedSerial();
    if (serial.isEmpty()) {
        setError(tr("No usable device selected."));
        return;
    }
    if (serial == m_loadedSerial && !m_all.isEmpty())
        return;
    fetch(serial);
}

void AppLister::refresh()
{
    m_loadedSerial.clear();
    load();
}

void AppLister::fetch(const QString &serial)
{
    const QString serverFile = ScrcpyManager::prepareServerFile();
    if (serverFile.isEmpty()) {
        setError(tr("Could not unpack the scrcpy server file."));
        return;
    }
    setError(QString());
    setLoading(true);

    m_adb->runOn(serial, {QStringLiteral("push"), serverFile, kRemoteJar}, this,
                 [this, serial](const AdbClient::Result &push) {
        if (!push.ok()) {
            finish(serial, tr("Could not copy the server to the phone: %1").arg(lastLine(push)), {});
            return;
        }
        m_adb->runOn(
            serial,
            {QStringLiteral("shell"), QStringLiteral("CLASSPATH=") + kRemoteJar,
             QStringLiteral("app_process"), QStringLiteral("/"),
             QStringLiteral("com.genymobile.scrcpy.Server"), QString::fromLatin1(ScrcpyConnection::kServerVersion),
             QStringLiteral("list_apps=true"), QStringLiteral("log_level=info")},
            this,
            [this, serial](const AdbClient::Result &list) {
                if (!list.started) {
                    finish(serial, lastLine(list), {});
                    return;
                }
                const QList<App> apps = parse(list.out + QLatin1Char('\n') + list.err);
                finish(serial, apps.isEmpty() ? tr("The phone returned no apps: %1").arg(lastLine(list)) : QString(), apps);
            },
            kListTimeoutMs);
    }, kPushTimeoutMs);
}

void AppLister::finish(const QString &serial, const QString &error, const QList<App> &apps)
{
    setLoading(false);
    setError(error);
    if (!error.isEmpty())
        return;
    m_all = apps;
    m_loadedSerial = serial;
    emit appsChanged();
}

void AppLister::setLoading(bool loading)
{
    if (loading == m_loading)
        return;
    m_loading = loading;
    emit loadingChanged();
}

void AppLister::setError(const QString &error)
{
    if (error == m_error)
        return;
    m_error = error;
    emit errorChanged();
}

// The server prints, after "List of apps:", one app per line: " * " (system) or " - " (the
// phone's own), the name padded with spaces to 30 characters, a space and the package.
// A name longer than 30 characters has its package on the next line.
QList<AppLister::App> AppLister::parse(const QString &output)
{
    QList<App> apps;
    bool inList = false;
    App pending; // a long name whose package is on the next line
    bool havePending = false;

    const QStringList lines = output.split(QLatin1Char('\n'));
    for (QString line : lines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);

        if (line.contains(QLatin1String("List of apps:"))) {
            inList = true;
            continue;
        }
        if (!inList)
            continue;

        if (havePending) {
            const QString package = line.trimmed();
            havePending = false;
            if (looksLikePackage(package)) {
                pending.package = package;
                apps.append(pending);
                continue;
            }
            // Not a package: the entry was incomplete; fall through and read this line normally.
        }

        const bool system = line.startsWith(QLatin1String(" * "));
        if (!system && !line.startsWith(QLatin1String(" - ")))
            continue;

        const QString rest = line.mid(3);
        App app;
        app.system = system;
        const QString package = rest.size() > kNameColumn + 1 && rest.at(kNameColumn) == QLatin1Char(' ')
            ? rest.mid(kNameColumn + 1).trimmed() : QString();
        if (looksLikePackage(package)) {
            app.name = rest.left(kNameColumn).trimmed();
            app.package = package;
            apps.append(app);
        } else {
            app.name = rest.trimmed();
            pending = app;
            havePending = true;
        }
    }

    std::sort(apps.begin(), apps.end(), [](const App &a, const App &b) {
        if (a.system != b.system)
            return !a.system; // the phone's own apps first
        const int byName = a.name.compare(b.name, Qt::CaseInsensitive);
        return byName != 0 ? byName < 0 : a.package < b.package;
    });
    return apps;
}
