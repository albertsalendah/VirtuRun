#pragma once

#include <QList>
#include <QObject>
#include <QString>

#include <functional>

class AdbClient;

// Moves the running app from the phone's own screen onto the virtual display, without
// restarting it. The app keeps its process, so Android Studio stays connected to it (its
// Stop button, the debugger and logcat keep working). Uses "am stack list" to find the
// app's stack and "am display move-stack" to move it; both exist on Android 10.
class DisplayMover : public QObject
{
    Q_OBJECT
public:
    // ok: the app is on the virtual display now. detail: why not, if it is not.
    using Done = std::function<void(bool ok, const QString &detail)>;

    struct Stacks {
        QList<int> toMove;     // stacks of the app that are on another display
        bool onTarget = false; // the app already has a stack on the target display
    };

    explicit DisplayMover(AdbClient *adb, QObject *parent = nullptr);

    // Right after Android Studio's Run the app may not have a task yet, so this tries again
    // for about three seconds before it gives up.
    void move(const QString &serial, const QString &package, int displayId, Done done);

    // True if the last "am stack list" used the newer "RootTask" wording (Android 12 and later).
    bool rootTaskFormat() const { return m_rootTaskFormat; }

    // Reads the output of "am stack list".
    static Stacks parseStackList(const QString &output, const QString &package, int displayId);

private:
    void attempt(const QString &serial, const QString &package, int displayId, int tryNumber, Done done);
    void moveStacks(const QString &serial, const QList<int> &stacks, int displayId, Done done);

    AdbClient *m_adb;
    bool m_rootTaskFormat = false;
};
