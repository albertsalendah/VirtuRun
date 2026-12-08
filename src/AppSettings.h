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
    void windowSizeChanged();

private:
    QString m_adbPath;
    QString m_scrcpyPath;
    int m_dpi = kDefaultDpi;
    int m_width = kDefaultWidth;
    int m_height = kDefaultHeight;
};
