#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class AdbClient;

// Checks that the adb program can be started. If it cannot, it offers the install command
// for this Linux distribution, to copy or to run through pkexec.
class AdbChecker : public QObject
{
    Q_OBJECT
    // adb could not be started at the last check.
    Q_PROPERTY(bool missing READ missing NOTIFY changed)
    // The install is running.
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // What is wrong, or how the install went.
    Q_PROPERTY(QString message READ message NOTIFY changed)
    // For the user to copy, for example "sudo pacman -S android-tools". Empty if the distribution is not known.
    Q_PROPERTY(QString installCommand READ installCommand CONSTANT)
    // The Install button can work: the distribution is known and pkexec exists.
    Q_PROPERTY(bool canInstall READ canInstall CONSTANT)

public:
    struct InstallPlan {
        QString display;        // what the user can type: "sudo pacman -S android-tools"
        QString program;        // what pkexec runs: "pacman"
        QStringList arguments;  // non-interactive, so no question is left unanswered
        bool isValid() const { return !program.isEmpty(); }
    };

    explicit AdbChecker(AdbClient *adb, QObject *parent = nullptr);

    bool missing() const { return m_missing; }
    bool busy() const { return m_busy; }
    QString message() const { return m_message; }
    QString installCommand() const { return m_plan.display; }
    bool canInstall() const { return m_canInstall; }

    // Starts "adb version" and updates `missing`. Safe to call at any time.
    Q_INVOKABLE void check();
    // Runs the install command through pkexec (asks for the password), then checks again.
    Q_INVOKABLE void install();
    Q_INVOKABLE void copyCommand();

    // The install plan for the text of /etc/os-release (empty plan if the distribution is not known).
    static InstallPlan planFor(const QString &osRelease);

signals:
    void changed();

private:
    void setState(bool missing, const QString &message);

    AdbClient *m_adb;
    InstallPlan m_plan;
    QString m_message;
    bool m_missing = false;
    bool m_busy = false;
    bool m_checking = false;
    bool m_canInstall = false;
};
