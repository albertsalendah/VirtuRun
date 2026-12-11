#include "AdbChecker.h"

#include "AdbClient.h"

#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
#include <QStandardPaths>

AdbChecker::AdbChecker(AdbClient *adb, QObject *parent)
    : QObject(parent), m_adb(adb)
{
    QFile file(QStringLiteral("/etc/os-release"));
    if (file.open(QIODevice::ReadOnly | QIODevice::Text))
        m_plan = planFor(QString::fromUtf8(file.readAll()));
    m_canInstall = m_plan.isValid() && !QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty();
}

AdbChecker::InstallPlan AdbChecker::planFor(const QString &osRelease)
{
    // ID=cachyos and ID_LIKE="arch" both count, so derived distributions are found too.
    QStringList ids;
    const QStringList lines = osRelease.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        QString value;
        if (line.startsWith(QLatin1String("ID=")))
            value = line.mid(3);
        else if (line.startsWith(QLatin1String("ID_LIKE=")))
            value = line.mid(8);
        else
            continue;
        value.remove(QLatin1Char('"')).remove(QLatin1Char('\''));
        ids += value.toLower().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    }
    const auto is = [&ids](std::initializer_list<const char *> names) {
        for (const char *name : names) {
            if (ids.contains(QLatin1String(name)))
                return true;
        }
        return false;
    };

    InstallPlan plan;
    if (is({"arch", "archlinux", "manjaro", "cachyos", "endeavouros"})) {
        plan.display = QStringLiteral("sudo pacman -S android-tools");
        plan.program = QStringLiteral("pacman");
        plan.arguments = {QStringLiteral("-S"), QStringLiteral("--noconfirm"), QStringLiteral("android-tools")};
    } else if (is({"fedora"})) {
        plan.display = QStringLiteral("sudo dnf install android-tools");
        plan.program = QStringLiteral("dnf");
        plan.arguments = {QStringLiteral("install"), QStringLiteral("-y"), QStringLiteral("android-tools")};
    } else if (is({"debian", "ubuntu"})) {
        plan.display = QStringLiteral("sudo apt install adb");
        plan.program = QStringLiteral("apt-get");
        plan.arguments = {QStringLiteral("install"), QStringLiteral("-y"), QStringLiteral("adb")};
    } else if (is({"opensuse", "suse", "opensuse-leap", "opensuse-tumbleweed"})) {
        plan.display = QStringLiteral("sudo zypper install android-tools");
        plan.program = QStringLiteral("zypper");
        plan.arguments = {QStringLiteral("--non-interactive"), QStringLiteral("install"), QStringLiteral("android-tools")};
    }
    return plan;
}

void AdbChecker::check()
{
    if (m_checking)
        return;
    m_checking = true;

    // "adb version" does not start the adb server; it only shows whether the program runs.
    m_adb->run({QStringLiteral("version")}, this, [this](const AdbClient::Result &r) {
        m_checking = false;
        if (r.started) {
            setState(false, QString());
            return;
        }
        // Keep the text of a failed install; otherwise explain what is missing.
        const QString text = m_busy ? m_message
                                    : tr("adb was not found (%1). VirtuRun needs it to talk to the phone.")
                                          .arg(m_adb->adbPath());
        setState(true, text);
    });
}

void AdbChecker::install()
{
    if (m_busy || !m_canInstall)
        return;
    m_busy = true;
    m_message = tr("Installing... Enter your password in the dialog.");
    emit changed();

    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        m_busy = false;
        m_message = tr("pkexec could not be started. Run the command in a terminal instead.");
        emit changed();
    });
    connect(process, &QProcess::finished, this, [this, process](int exitCode, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(process->readAll()).trimmed();
        process->deleteLater();
        m_busy = false;
        if (status == QProcess::NormalExit && exitCode == 0) {
            m_message = tr("Installed. Checking again...");
            emit changed();
            check();
            return;
        }
        // pkexec ends with 126 or 127 when the password dialog was cancelled or refused.
        if (exitCode == 126 || exitCode == 127) {
            m_message = tr("The install was cancelled or not authorized.");
        } else {
            const QString last = output.section(QLatin1Char('\n'), -1).trimmed();
            m_message = tr("The install failed: %1").arg(last.isEmpty() ? tr("unknown error") : last);
        }
        emit changed();
    });
    process->start(QStringLiteral("pkexec"), QStringList{m_plan.program} + m_plan.arguments);
}

void AdbChecker::copyCommand()
{
    if (!m_plan.display.isEmpty())
        QGuiApplication::clipboard()->setText(m_plan.display);
}

void AdbChecker::setState(bool missing, const QString &message)
{
    if (missing == m_missing && message == m_message)
        return;
    m_missing = missing;
    m_message = message;
    emit changed();
}
