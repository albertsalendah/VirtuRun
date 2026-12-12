#pragma once

#include <QObject>
#include <QSize>
#include <QString>

// User settings, stored with QSettings and exposed to QML.
class AppSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString adbPath READ adbPath WRITE setAdbPath NOTIFY adbPathChanged)
    Q_PROPERTY(QString scrcpyPath READ scrcpyPath WRITE setScrcpyPath NOTIFY scrcpyPathChanged)
    Q_PROPERTY(int dpi READ dpi WRITE setDpi NOTIFY dpiChanged)
    Q_PROPERTY(int windowWidth READ windowWidth WRITE setWindowWidth NOTIFY windowSizeChanged)
    Q_PROPERTY(int windowHeight READ windowHeight WRITE setWindowHeight NOTIFY windowSizeChanged)
    Q_PROPERTY(bool startupNotification READ startupNotification WRITE setStartupNotification NOTIFY startupNotificationChanged)
    Q_PROPERTY(bool ownClient READ ownClient WRITE setOwnClient NOTIFY ownClientChanged)
    Q_PROPERTY(bool hideNavigationBar READ hideNavigationBar WRITE setHideNavigationBar NOTIFY hideNavigationBarChanged)
    Q_PROPERTY(bool autoOpenScreen READ autoOpenScreen WRITE setAutoOpenScreen NOTIFY autoOpenScreenChanged)
    Q_PROPERTY(bool keepAttached READ keepAttached WRITE setKeepAttached NOTIFY keepAttachedChanged)
    Q_PROPERTY(bool startWithLogin READ startWithLogin WRITE setStartWithLogin NOTIFY startWithLoginChanged)
    Q_PROPERTY(bool checkUpdatesAtStart READ checkUpdatesAtStart WRITE setCheckUpdatesAtStart NOTIFY checkUpdatesAtStartChanged)

public:
    static constexpr int kDefaultDpi = 210;
    static constexpr int kDefaultWidth = 600;
    static constexpr int kDefaultHeight = 960;

    explicit AppSettings(QObject *parent = nullptr);

    QString adbPath() const { return m_adbPath; }
    void setAdbPath(const QString &path);

    QString scrcpyPath() const { return m_scrcpyPath; }
    void setScrcpyPath(const QString &path);

    int dpi() const { return m_dpi; }
    void setDpi(int dpi);

    bool startupNotification() const { return m_startupNotification; }
    void setStartupNotification(bool enabled);

    // Show the app in VirtuRun's own viewer (true) or in a window of the scrcpy program (false).
    bool ownClient() const { return m_ownClient; }
    void setOwnClient(bool enabled);

    // Cut the virtual display's navigation bar out of the picture (own viewer only).
    bool hideNavigationBar() const { return m_hideNavigationBar; }
    void setHideNavigationBar(bool hide);

    // Open the phone's screen when the window shows up with a phone connected and nothing running.
    bool autoOpenScreen() const { return m_autoOpenScreen; }
    void setAutoOpenScreen(bool enabled);

    // Move the app that Android Studio started onto the virtual display instead of restarting it
    // there, so Android Studio stays connected to it (Stop button, debugger, logcat).
    bool keepAttached() const { return m_keepAttached; }
    void setKeepAttached(bool enabled);

    // Start VirtuRun when the user logs in (Linux: a file in ~/.config/autostart; it is the
    // file that decides, so the switch is right even if the file was removed by hand).
    bool startWithLogin() const;
    void setStartWithLogin(bool enabled);

    // Ask GitHub for a newer version when VirtuRun starts (off by default: no network use unasked).
    bool checkUpdatesAtStart() const { return m_checkUpdatesAtStart; }
    void setCheckUpdatesAtStart(bool enabled);

    int windowWidth() const { return m_width; }
    void setWindowWidth(int width);
    int windowHeight() const { return m_height; }
    void setWindowHeight(int height);

    QSize windowSize() const { return QSize(m_width, m_height); }
    void setWindowSize(const QSize &size);

    Q_INVOKABLE void resetDisplayDefaults();

signals:
    void adbPathChanged();
    void scrcpyPathChanged();
    void dpiChanged();
    void startupNotificationChanged();
    void ownClientChanged();
    void hideNavigationBarChanged();
    void autoOpenScreenChanged();
    void keepAttachedChanged();
    void startWithLoginChanged();
    void checkUpdatesAtStartChanged();
    void windowSizeChanged();

private:
    QString m_adbPath;
    QString m_scrcpyPath;
    int m_dpi = kDefaultDpi;
    bool m_startupNotification = true;
    bool m_ownClient = true;
    bool m_hideNavigationBar = true;
    bool m_autoOpenScreen = true;
    bool m_keepAttached = true;
    bool m_checkUpdatesAtStart = false;
    int m_width = kDefaultWidth;
    int m_height = kDefaultHeight;
};
