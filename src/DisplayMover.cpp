#include "DisplayMover.h"

#include "AdbClient.h"

#include <QRegularExpression>
#include <QTimer>

#include <memory>

namespace {
constexpr int kMaxTries = 6;
constexpr int kRetryMs = 500;

QString shortOutput(const AdbClient::Result &r)
{
    if (!r.started)
        return QStringLiteral("adb could not be started");
    return (r.out + QLatin1Char('\n') + r.err).trimmed().section(QLatin1Char('\n'), 0, 1).simplified();
}

// For the short answer of a command (not for the stack list, which may mention anything).
bool looksFailed(const AdbClient::Result &r)
{
    const QString all = r.out + r.err;
    return !r.ok() || all.contains(QLatin1String("Error")) || all.contains(QLatin1String("Exception"))
        || all.contains(QLatin1String("Unknown"));
}

// Android 10 calls them "Stack id=", newer versions "RootTask id=".
bool hasStackHeader(const QString &output)
{
    return output.contains(QLatin1String("Stack id=")) || output.contains(QLatin1String("RootTask id="));
}
} // namespace

DisplayMover::DisplayMover(AdbClient *adb, QObject *parent)
    : QObject(parent), m_adb(adb)
{
}

void DisplayMover::move(const QString &serial, const QString &package, int displayId, Done done)
{
    attempt(serial, package, displayId, 1, std::move(done));
}

void DisplayMover::attempt(const QString &serial, const QString &package, int displayId, int tryNumber, Done done)
{
    m_adb->runOn(serial, {QStringLiteral("shell"), QStringLiteral("am"), QStringLiteral("stack"), QStringLiteral("list")},
                 this, [this, serial, package, displayId, tryNumber, done](const AdbClient::Result &r) {
        // The command is missing (newer Android) or failed: there is nothing to retry.
        if (!r.ok() || !hasStackHeader(r.out)) {
            done(false, QStringLiteral("am stack list is not available: ") + shortOutput(r));
            return;
        }
        m_rootTaskFormat = r.out.contains(QLatin1String("RootTask id="));
        const Stacks stacks = parseStackList(r.out, package, displayId);
        if (!stacks.toMove.isEmpty()) {
            moveStacks(serial, stacks.toMove, displayId, done);
        } else if (stacks.onTarget) {
            done(true, QStringLiteral("the app is already on the virtual display"));
        } else if (tryNumber < kMaxTries) {
            QTimer::singleShot(kRetryMs, this, [this, serial, package, displayId, tryNumber, done]() {
                attempt(serial, package, displayId, tryNumber + 1, done);
            });
        } else {
            done(false, QStringLiteral("the app is not running"));
        }
    });
}

void DisplayMover::moveStacks(const QString &serial, const QList<int> &stacks, int displayId, Done done)
{
    auto remaining = std::make_shared<int>(stacks.size());
    auto failure = std::make_shared<QString>();
    for (const int stack : stacks) {
        m_adb->runOn(serial,
                     {QStringLiteral("shell"), QStringLiteral("am"), QStringLiteral("display"),
                      QStringLiteral("move-stack"), QString::number(stack), QString::number(displayId)},
                     this, [remaining, failure, done](const AdbClient::Result &r) {
            if (looksFailed(r) && failure->isEmpty())
                *failure = QStringLiteral("move-stack failed: ") + shortOutput(r);
            if (--*remaining == 0)
                done(failure->isEmpty(), *failure);
        });
    }
}

// "am stack list" prints "Stack id=40 bounds=... displayId=0 userId=0" (newer Android: "RootTask
// id=53 ...") and below it one line per task: " taskId=197: com.pkg/com.pkg.MainActivity bounds=...".
DisplayMover::Stacks DisplayMover::parseStackList(const QString &output, const QString &package, int displayId)
{
    static const QRegularExpression stackLine(QStringLiteral(R"(^\s*(?:Stack|RootTask) id=(\d+)\b.*\bdisplayId=(\d+))"));
    static const QRegularExpression taskLine(QStringLiteral(R"(\btaskId=\d+: ([\w.$]+)/)"));

    Stacks result;
    int stack = -1;
    int stackDisplay = -1;
    bool hasApp = false;
    const auto flush = [&]() {
        if (stack < 0 || !hasApp)
            return;
        if (stackDisplay == displayId)
            result.onTarget = true;
        else
            result.toMove.append(stack);
    };

    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const auto s = stackLine.match(line);
        if (s.hasMatch()) {
            flush();
            stack = s.captured(1).toInt();
            stackDisplay = s.captured(2).toInt();
            hasApp = false;
            continue;
        }
        const auto t = taskLine.match(line);
        if (t.hasMatch() && t.captured(1) == package)
            hasApp = true;
    }
    flush();
    return result;
}
