#include "LaunchPolicy.h"

#include <QSettings>
#include <QVariantMap>

LaunchPolicy::LaunchPolicy(QObject *parent)
    : QObject(parent)
{
    load();
}

void LaunchPolicy::load()
{
    QSettings s;
    m_allowed = s.value("rules/allowed").toStringList();
    m_ignored = s.value("rules/ignored").toStringList();
    m_popupWindow = s.value("prompt/popupWindow", true).toBool();
}

void LaunchPolicy::save() const
{
    QSettings s;
    s.setValue("rules/allowed", m_allowed);
    s.setValue("rules/ignored", m_ignored);
    s.setValue("prompt/popupWindow", m_popupWindow);
}

void LaunchPolicy::setPopupWindow(bool popup)
{
    if (popup == m_popupWindow)
        return;
    m_popupWindow = popup;
    save();
    emit popupWindowChanged();
}

QVariantList LaunchPolicy::rules() const
{
    QVariantList list;
    QStringList all = m_allowed + m_ignored;
    all.sort();
    for (const QString &package : std::as_const(all)) {
        list.append(QVariantMap{
            {QStringLiteral("package"), package},
            {QStringLiteral("allowed"), m_allowed.contains(package)},
        });
    }
    return list;
}

void LaunchPolicy::handleLaunch(const QString &package)
{
    if (m_allowed.contains(package)) {
        emit openRequested(package);
        return;
    }
    if (m_ignored.contains(package))
        return;
    if (m_pending.contains(package)) // already asking about it
        return;

    m_pending.append(package);
    emit pendingChanged();
    emit promptNeeded(package);
}

void LaunchPolicy::allowPending()
{
    if (m_pending.isEmpty())
        return;
    const QString package = m_pending.takeFirst();
    m_allowed.append(package);
    save();
    emit pendingChanged();
    emit rulesChanged();
    emit openRequested(package);
}

void LaunchPolicy::ignorePending()
{
    if (m_pending.isEmpty())
        return;
    m_ignored.append(m_pending.takeFirst());
    save();
    emit pendingChanged();
    emit rulesChanged();
}

void LaunchPolicy::setAllowed(const QString &package, bool allowed)
{
    m_allowed.removeAll(package);
    m_ignored.removeAll(package);
    (allowed ? m_allowed : m_ignored).append(package);
    save();
    emit rulesChanged();
}

void LaunchPolicy::forget(const QString &package)
{
    m_allowed.removeAll(package);
    m_ignored.removeAll(package);
    save();
    emit rulesChanged();
}
