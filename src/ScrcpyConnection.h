#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>
#include <QThread>

#include <atomic>

class QProcess;
class QTcpServer;
class QTcpSocket;

// One connection to the scrcpy server on a phone: pushes the server file, opens the
// adb tunnel, starts the server, then reads and decodes the video on its own thread.
// Signals from the thread arrive in the thread that owns this object (queued).
// A connection is used once: create a new one for every session.
class ScrcpyConnection : public QThread
{
    Q_OBJECT
public:
    struct Options {
        QString adb = QStringLiteral("adb");
        QString serial;
        QString serverFile;           // the scrcpy-server file to push
        QString newDisplay;           // virtual display, "WxH/DPI"
        bool systemDecorations = true; // needed for Home to work
    };
    // Must match the server file exactly.
    static constexpr const char *kServerVersion = "5.0.1";

    explicit ScrcpyConnection(const Options &options, QObject *parent = nullptr);
    ~ScrcpyConnection() override;

    // Asks the thread to end and returns at once; `finished()` follows.
    void stop();

    bool controlConnected() const;
    // Sends one control message (see ControlMessages.h). False if it could not be sent.
    bool send(const QByteArray &message);

signals:
    void status(const QString &text);
    // The connection could not be set up, or ended without being asked to. `status` carries the same text.
    void failed(const QString &reason);
    void frame(const QImage &image);
    // The control socket can be used with send().
    void controlReady();
    // The server created the virtual display with this id.
    void displayCreated(int displayId);

protected:
    void run() override;

private:
    void streamVideo(QTcpSocket *video, QTcpSocket *control);
    void pollServerOutput();
    void adoptControl(QTcpSocket *control);
    void fail(const QString &reason);
    QTcpSocket *accept(QTcpServer &listener, QProcess &server, int timeoutMs);
    bool readFully(QTcpSocket *socket, char *buffer, qint64 length);
    bool adb(const QStringList &args, QString *output = nullptr);

    Options m_opt;
    std::atomic<bool> m_stop{false};
    QTcpSocket *m_control = nullptr; // lives in the owner's thread
    QProcess *m_server = nullptr;    // the adb process running the server (worker thread only)
    QByteArray m_serverOutput;
    QString m_lastServerError;
};
