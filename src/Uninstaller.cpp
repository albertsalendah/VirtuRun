#include "Uninstaller.h"

#include "AdbClient.h"
#include "DeviceManager.h"

namespace {
constexpr int kUninstallTimeoutMs = 60000;
}

Uninstaller::Uninstaller(AdbClient *adb, DeviceManager *devices, QObject *parent)
    : QObject(parent), m_adb(adb), m_devices(devices)
{
}

void Uninstaller::uninstall(const QString &package)
{
    if (m_busy || package.isEmpty())
        return;

    const QString serial = m_devices->selectedSerial();
    if (serial.isEmpty()) {
        setStatus(tr("No usable device selected."));
        return;
    }

    setBusy(true);
    setStatus(tr("Uninstalling %1...").arg(package));
    emit aboutToUninstall(package);

    m_adb->runOn(
        serial, {QStringLiteral("uninstall"), package}, this,
        [this, package](const AdbClient::Result &r) {
            setBusy(false);

            if (!r.started) {
                setStatus(tr("adb not found (%1).").arg(m_adb->adbPath()));
                return;
            }

            // adb prints "Success" or "Failure [REASON]".
            if (r.out.contains(QLatin1String("Success"))) {
                setStatus(tr("Uninstalled %1.").arg(package));
                emit uninstalled(package);
                return;
            }

            QString reason = (r.out + QLatin1Char('\n') + r.err).trimmed();
            reason = reason.section(QLatin1Char('\n'), 0, 0).trimmed();
            if (reason.isEmpty())
                reason = tr("unknown error");
            setStatus(tr("Could not uninstall %1: %2").arg(package, reason));
        },
        kUninstallTimeoutMs);
}

void Uninstaller::setBusy(bool busy)
{
    if (busy == m_busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void Uninstaller::setStatus(const QString &status)
{
    if (status == m_status)
        return;
    m_status = status;
    emit statusChanged();
}
