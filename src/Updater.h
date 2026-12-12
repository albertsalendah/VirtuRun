#pragma once

#include <QNetworkAccessManager>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>

class QNetworkReply;

// Compares this build with GitHub's main branch and, on Arch-based systems, builds and installs
// the newest version of the package (the PKGBUILD from the repository, built in the cache folder,
// installed with pkexec). Elsewhere the Update button is not offered; the GitHub page is.
class Updater : public QObject
{
    Q_OBJECT
    // The commit this program was built from, shortened ("unknown" outside a Git checkout).
    Q_PROPERTY(QString installed READ installed CONSTANT)
    // idle, checking, upToDate, available, local (not on GitHub / newer), unknown,
    // building, installing, done, error
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    // The last lines of the build or install output.
    Q_PROPERTY(QString log READ log NOTIFY changed)
    // A check or an update is running.
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // The Update button can work here (Arch tools are present).
    Q_PROPERTY(bool canInstall READ canInstall CONSTANT)
    Q_PROPERTY(QString repoUrl READ repoUrl CONSTANT)

public:
    // `commit`, `cacheDir` and `apiBase` are for tests; normally the built-in commit, the cache
    // folder and GitHub's API are used.
    explicit Updater(QObject *parent = nullptr, const QString &commit = QString(),
                     const QString &cacheDir = QString(), const QString &apiBase = QString());

    QString installed() const;
    QString state() const { return m_state; }
    QString message() const { return m_message; }
    QString log() const { return m_log.join(QLatin1Char('\n')); }
    bool busy() const { return m_busy; }
    bool canInstall() const { return m_canInstall; }
    QString repoUrl() const;

    // Asks GitHub whether main is ahead of this build.
    Q_INVOKABLE void check();
    // Builds and installs the newest package.
    Q_INVOKABLE void update();
    // Starts the program again (the installed one after an update) and ends this one.
    Q_INVOKABLE void restart();

    // The same as check(), but a tray notification follows if an update exists.
    void checkAtStart();

signals:
    void changed();
    void updateFound(const QString &text);

private:
    QNetworkReply *get(const QUrl &url, bool json);
    void handleCompare(QNetworkReply *reply);
    void downloadRecipe();
    void build();
    void install(const QString &package);
    void appendLog(const QByteArray &data);
    void fail(const QString &message);
    void set(const QString &state, const QString &message, bool busy);

    QNetworkAccessManager m_net;
    QString m_commit;
    QString m_dir;
    QString m_exe;
    QString m_apiBase;
    QString m_state = QStringLiteral("idle");
    QString m_message;
    QStringList m_log;
    bool m_busy = false;
    bool m_canInstall = false;
    bool m_notifyWhenFound = false;
};
