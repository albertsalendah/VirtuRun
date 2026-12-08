#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

// Decides what happens when an app launch is detected: open it in scrcpy
// (allowed), do nothing (ignored), or ask the user once (new package).
class LaunchPolicy : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString pendingPackage READ pendingPackage NOTIFY pendingChanged)
    Q_PROPERTY(int pendingCount READ pendingCount NOTIFY pendingChanged)
    Q_PROPERTY(bool popupWindow READ popupWindow WRITE setPopupWindow NOTIFY popupWindowChanged)
    Q_PROPERTY(QVariantList rules READ rules NOTIFY rulesChanged)

public:
    explicit LaunchPolicy(QObject *parent = nullptr);

    QString pendingPackage() const { return m_pending.isEmpty() ? QString() : m_pending.first(); }
    int pendingCount() const { return m_pending.size(); }

    bool popupWindow() const { return m_popupWindow; }
    void setPopupWindow(bool popup);

    // [{package, allowed}] sorted by package name.
    QVariantList rules() const;

    // Called for every detected launch.
    void handleLaunch(const QString &package);

    // Answers for the package currently being asked about.
    Q_INVOKABLE void allowPending();
    Q_INVOKABLE void ignorePending();

    // Changes a remembered answer, or removes it so the user is asked again.
    Q_INVOKABLE void setAllowed(const QString &package, bool allowed);
    Q_INVOKABLE void forget(const QString &package);

signals:
    // The app should be shown in scrcpy.
    void openRequested(const QString &package);
    // A new package needs an answer.
    void promptNeeded(const QString &package);
    void pendingChanged();
    void popupWindowChanged();
    void rulesChanged();

private:
    void load();
    void save() const;

    QStringList m_allowed;
    QStringList m_ignored;
    QStringList m_pending;
    bool m_popupWindow = true;
};
