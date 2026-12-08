#include "AdbClient.h"

#include <QPointer>
#include <QProcess>
#include <QTimer>

#include <memory>

AdbClient::AdbClient(QObject *parent)
    : QObject(parent)
{
}

void AdbClient::run(const QStringList &args, QObject *context, Callback callback,
                    int timeoutMs)
{
    auto *proc = new QProcess(this);
    QPointer<QObject> ctx(context);
    auto delivered = std::make_shared<bool>(false);

    // Delivers the result exactly once, whichever signal fires first.
    auto finish = [proc, ctx, callback, delivered](bool started) {
        if (*delivered)
            return;
        *delivered = true;

        Result r;
        r.started = started;
        if (started) {
            r.exitCode = proc->exitStatus() == QProcess::NormalExit ? proc->exitCode() : -1;
            r.out = QString::fromUtf8(proc->readAllStandardOutput());
            r.err = QString::fromUtf8(proc->readAllStandardError());
        }
        proc->deleteLater();
        if (ctx && callback)
            callback(r);
    };

    connect(proc, &QProcess::finished, this,
            [finish](int, QProcess::ExitStatus) { finish(true); });
    connect(proc, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finish(false);
    });

    // Kill a command that hangs; "finished" then reports it as a failure.
    QTimer::singleShot(timeoutMs, proc, [proc]() {
        if (proc->state() != QProcess::NotRunning)
            proc->kill();
    });

    proc->start(m_adbPath, args);
}

void AdbClient::runOn(const QString &serial, const QStringList &args, QObject *context,
                      Callback callback, int timeoutMs)
{
    run(QStringList{QStringLiteral("-s"), serial} + args, context, std::move(callback),
        timeoutMs);
}
