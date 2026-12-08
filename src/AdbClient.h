#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

// Runs one-shot adb commands asynchronously.
class AdbClient : public QObject
{
    Q_OBJECT
public:
    struct Result {
        bool started = false; // false if the adb binary could not be started
        int exitCode = -1;
        QString out;
        QString err;

        bool ok() const { return started && exitCode == 0; }
    };
    using Callback = std::function<void(const Result &)>;

    explicit AdbClient(QObject *parent = nullptr);

    QString adbPath() const { return m_adbPath; }
    void setAdbPath(const QString &path) { m_adbPath = path; }

    // Runs "adb <args>". The callback is skipped if `context` is destroyed first.
    void run(const QStringList &args, QObject *context, Callback callback,
             int timeoutMs = 15000);

    // Runs "adb -s <serial> <args>".
    void runOn(const QString &serial, const QStringList &args, QObject *context,
               Callback callback, int timeoutMs = 15000);

private:
    QString m_adbPath = QStringLiteral("adb");
};
