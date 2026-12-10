#include "AppSettings.h"

#include <QSettings>
#include <QtGlobal>

AppSettings::AppSettings(QObject *parent)
    : QObject(parent)
{
    QSettings s;
    m_adbPath = s.value("adb/path", "adb").toString();
    m_scrcpyPath = s.value("scrcpy/path", "scrcpy").toString();
    m_dpi = qBound(72, s.value("scrcpy/dpi", kDefaultDpi).toInt(), 1000);
    m_width = qBound(100, s.value("scrcpy/width", kDefaultWidth).toInt(), 8000);
    m_height = qBound(100, s.value("scrcpy/height", kDefaultHeight).toInt(), 8000);
    m_startupNotification = s.value("ui/startupNotification", true).toBool();
    m_ownClient = s.value("viewer/ownClient", true).toBool();
    m_hideNavigationBar = s.value("viewer/hideNavigationBar", true).toBool();
    m_autoOpenScreen = s.value("viewer/autoOpenScreen", true).toBool();
    m_keepAttached = s.value("viewer/keepAttached", true).toBool();
}

void AppSettings::setAdbPath(const QString &path)
{
    // An empty path means "find it in PATH".
    const QString value = path.trimmed().isEmpty() ? QStringLiteral("adb") : path.trimmed();
    if (value == m_adbPath)
        return;
    m_adbPath = value;
    QSettings().setValue("adb/path", m_adbPath);
    emit adbPathChanged();
}

void AppSettings::setScrcpyPath(const QString &path)
{
    const QString value = path.trimmed().isEmpty() ? QStringLiteral("scrcpy") : path.trimmed();
    if (value == m_scrcpyPath)
        return;
    m_scrcpyPath = value;
    QSettings().setValue("scrcpy/path", m_scrcpyPath);
    emit scrcpyPathChanged();
}

void AppSettings::setDpi(int dpi)
{
    dpi = qBound(72, dpi, 1000);
    if (dpi == m_dpi)
        return;
    m_dpi = dpi;
    QSettings().setValue("scrcpy/dpi", m_dpi);
    emit dpiChanged();
}

void AppSettings::setWindowWidth(int width)
{
    setWindowSize(QSize(width, m_height));
}

void AppSettings::setWindowHeight(int height)
{
    setWindowSize(QSize(m_width, height));
}

void AppSettings::setWindowSize(const QSize &size)
{
    const int width = qBound(100, size.width(), 8000);
    const int height = qBound(100, size.height(), 8000);
    if (width == m_width && height == m_height)
        return;
    m_width = width;
    m_height = height;
    QSettings s;
    s.setValue("scrcpy/width", m_width);
    s.setValue("scrcpy/height", m_height);
    emit windowSizeChanged();
}

void AppSettings::resetDisplayDefaults()
{
    setDpi(kDefaultDpi);
    setWindowSize(QSize(kDefaultWidth, kDefaultHeight));
}

void AppSettings::setStartupNotification(bool enabled)
{
    if (enabled == m_startupNotification)
        return;
    m_startupNotification = enabled;
    QSettings().setValue("ui/startupNotification", m_startupNotification);
    emit startupNotificationChanged();
}

void AppSettings::setOwnClient(bool enabled)
{
    if (enabled == m_ownClient)
        return;
    m_ownClient = enabled;
    QSettings().setValue("viewer/ownClient", m_ownClient);
    emit ownClientChanged();
}

void AppSettings::setHideNavigationBar(bool hide)
{
    if (hide == m_hideNavigationBar)
        return;
    m_hideNavigationBar = hide;
    QSettings().setValue("viewer/hideNavigationBar", m_hideNavigationBar);
    emit hideNavigationBarChanged();
}

void AppSettings::setAutoOpenScreen(bool enabled)
{
    if (enabled == m_autoOpenScreen)
        return;
    m_autoOpenScreen = enabled;
    QSettings().setValue("viewer/autoOpenScreen", m_autoOpenScreen);
    emit autoOpenScreenChanged();
}

void AppSettings::setKeepAttached(bool enabled)
{
    if (enabled == m_keepAttached)
        return;
    m_keepAttached = enabled;
    QSettings().setValue("viewer/keepAttached", m_keepAttached);
    emit keepAttachedChanged();
}
