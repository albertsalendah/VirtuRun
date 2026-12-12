#include "Updater.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxyFactory>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>

#ifndef VIRTURUN_COMMIT
#define VIRTURUN_COMMIT "unknown"
#endif

namespace {
const QString kRepo = QStringLiteral("albertsalendah/VirtuRun");
const QString kRecipeUrl =
    QStringLiteral("https://raw.githubusercontent.com/albertsalendah/VirtuRun/main/packaging/arch/PKGBUILD");
// What makepkg needs on the machine (makepkg is run without installing dependencies itself).
const QStringList kBuildTools{QStringLiteral("git"), QStringLiteral("cmake"), QStringLiteral("ninja"),
                              QStringLiteral("qt6-base"), QStringLiteral("qt6-declarative"),
                              QStringLiteral("ffmpeg"), QStringLiteral("android-tools")};
constexpr int kLogLines = 8;
constexpr int kNetworkTimeoutMs = 15000;

QString lastLine(const QString &text)
{
    return text.trimmed().section(QLatin1Char('\n'), -1).trimmed();
}
} // namespace

Updater::Updater(QObject *parent, const QString &commit, const QString &cacheDir, const QString &apiBase)
    : QObject(parent),
      m_commit(commit.isEmpty() ? QString::fromLatin1(VIRTURUN_COMMIT) : commit),
      m_dir(cacheDir.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/update")
                               : cacheDir),
      m_exe(QCoreApplication::applicationFilePath()),
      m_apiBase(apiBase.isEmpty() ? QStringLiteral("https://api.github.com") : apiBase)
{
    m_canInstall = !QStandardPaths::findExecutable(QStringLiteral("pacman")).isEmpty()
        && !QStandardPaths::findExecutable(QStringLiteral("makepkg")).isEmpty()
        && !QStandardPaths::findExecutable(QStringLiteral("pkexec")).isEmpty()
        && !QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty();
}

QString Updater::installed() const
{
    return m_commit == QLatin1String("unknown") ? m_commit : m_commit.left(7);
}

QString Updater::repoUrl() const
{
    return QStringLiteral("https://github.com/") + kRepo;
}

void Updater::set(const QString &state, const QString &message, bool busy)
{
    m_state = state;
    m_message = message;
    m_busy = busy;
    emit changed();
}

void Updater::fail(const QString &message)
{
    set(QStringLiteral("error"), message, false);
}

QNetworkReply *Updater::get(const QUrl &url, bool json)
{
    // The system's proxy settings (environment variables) apply to this manager only.
    m_net.setProxy(QNetworkProxyFactory::systemProxyForQuery(QNetworkProxyQuery(url))
                       .value(0, QNetworkProxy(QNetworkProxy::NoProxy)));
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "VirtuRun");
    if (json)
        request.setRawHeader("Accept", "application/vnd.github+json");
    request.setTransferTimeout(kNetworkTimeoutMs);
    return m_net.get(request);
}

void Updater::checkAtStart()
{
    m_notifyWhenFound = true;
    check();
}

// ---------------------------------------------------------------- check
void Updater::check()
{
    if (m_busy)
        return;
    const bool notify = m_notifyWhenFound;
    m_notifyWhenFound = false;

    if (m_commit == QLatin1String("unknown")) {
        set(QStringLiteral("unknown"),
            tr("This build does not know its version (it was not built from a Git checkout), so it cannot be compared."),
            false);
        return;
    }
    set(QStringLiteral("checking"), tr("Asking GitHub..."), true);

    // "compare" tells whether main is ahead of this build, and by how many commits.
    QNetworkReply *reply = get(
        QUrl(QStringLiteral("%1/repos/%2/compare/%3...main").arg(m_apiBase, kRepo, m_commit)), true);
    connect(reply, &QNetworkReply::finished, this, [this, reply, notify]() {
        reply->deleteLater();
        handleCompare(reply);
        if (notify && m_state == QLatin1String("available"))
            emit updateFound(m_message);
    });
}

void Updater::handleCompare(QNetworkReply *reply)
{
    const int http = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray body = reply->readAll();

    if (http == 404) {
        set(QStringLiteral("local"),
            tr("This build (%1) is not on GitHub, so there is nothing to compare. It may contain changes that were not pushed.")
                .arg(installed()),
            false);
        return;
    }
    if (http == 403 || http == 429) {
        fail(tr("GitHub refused the request (too many checks?). Try again later."));
        return;
    }
    if (http == 0) {
        fail(tr("Could not reach GitHub: %1").arg(reply->errorString()));
        return;
    }
    if (http != 200) {
        fail(tr("GitHub answered with error %1.").arg(http));
        return;
    }

    const QJsonObject json = QJsonDocument::fromJson(body).object();
    const QString status = json.value(QLatin1String("status")).toString();
    const int ahead = json.value(QLatin1String("ahead_by")).toInt();
    const int behind = json.value(QLatin1String("behind_by")).toInt();

    if (status == QLatin1String("identical")) {
        set(QStringLiteral("upToDate"), tr("VirtuRun is up to date (%1).").arg(installed()), false);
    } else if (status == QLatin1String("ahead") || status == QLatin1String("diverged")) {
        QString text = tr("%n new commit(s) on GitHub.", "", ahead);
        if (status == QLatin1String("diverged"))
            text += QLatin1Char(' ') + tr("This build also has changes that are not on GitHub; an update replaces them.");
        set(QStringLiteral("available"), text, false);
    } else if (status == QLatin1String("behind")) {
        set(QStringLiteral("local"),
            tr("This build is newer than GitHub (%n commit(s) not pushed).", "", behind), false);
    } else {
        fail(tr("GitHub's answer could not be read."));
    }
}

// ---------------------------------------------------------------- update (Arch)
void Updater::update()
{
    if (m_busy || !m_canInstall)
        return;
    m_log.clear();
    set(QStringLiteral("building"), tr("Checking the build tools..."), true);

    // "pacman -T" prints the packages that are not installed, one per line.
    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        fail(tr("pacman could not be started."));
    });
    connect(process, &QProcess::finished, this, [this, process](int exitCode, QProcess::ExitStatus status) {
        const QString output = QString::fromUtf8(process->readAll()).trimmed();
        process->deleteLater();
        if (status != QProcess::NormalExit || (exitCode != 0 && exitCode != 127)) {
            fail(tr("pacman could not check the build tools: %1").arg(lastLine(output)));
            return;
        }
        if (!output.isEmpty()) {
            const QString missing = output.simplified();
            fail(tr("These packages are missing: %1. Install them with: sudo pacman -S %1").arg(missing));
            return;
        }
        downloadRecipe();
    });
    process->start(QStringLiteral("pacman"), QStringList{QStringLiteral("-T")} + kBuildTools);
}

void Updater::downloadRecipe()
{
    set(QStringLiteral("building"), tr("Downloading the package recipe..."), true);
    QNetworkReply *reply = get(QUrl(kRecipeUrl), false);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray recipe = reply->readAll();
        if (reply->error() != QNetworkReply::NoError || !recipe.contains("pkgname=")) {
            fail(tr("Could not download the package recipe: %1").arg(reply->errorString()));
            return;
        }
        QDir().mkpath(m_dir);
        QFile file(m_dir + QStringLiteral("/PKGBUILD"));
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            fail(tr("Could not write %1").arg(file.fileName()));
            return;
        }
        file.write(recipe);
        file.close();
        build();
    });
}

void Updater::build()
{
    QDir(m_dir + QStringLiteral("/out")).removeRecursively();
    set(QStringLiteral("building"), tr("Building the new version (this takes a minute or two)..."), true);

    auto *process = new QProcess(this);
    process->setWorkingDirectory(m_dir);
    process->setProcessChannelMode(QProcess::MergedChannels);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PKGDEST"), m_dir + QStringLiteral("/out"));
    process->setProcessEnvironment(env);

    connect(process, &QProcess::readyReadStandardOutput, this,
            [this, process]() { appendLog(process->readAllStandardOutput()); });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        fail(tr("makepkg could not be started."));
    });
    connect(process, &QProcess::finished, this, [this, process](int exitCode, QProcess::ExitStatus status) {
        appendLog(process->readAllStandardOutput());
        process->deleteLater();
        if (status != QProcess::NormalExit || exitCode != 0) {
            fail(tr("The build failed. The last lines of its output are below."));
            return;
        }
        // The debug package (if makepkg made one) is not wanted.
        QDir out(m_dir + QStringLiteral("/out"));
        QString package;
        const QStringList files = out.entryList({QStringLiteral("*.pkg.tar.*")}, QDir::Files);
        for (const QString &name : files) {
            if (name.endsWith(QLatin1String(".sig")) || name.contains(QLatin1String("-debug-")))
                continue;
            package = out.filePath(name);
            break;
        }
        if (package.isEmpty()) {
            fail(tr("The build finished, but no package was found."));
            return;
        }
        install(package);
    });
    process->start(QStringLiteral("makepkg"),
                   {QStringLiteral("-f"), QStringLiteral("--noconfirm"), QStringLiteral("--nocolor"),
                    QStringLiteral("--noprogressbar")});
}

void Updater::install(const QString &package)
{
    set(QStringLiteral("installing"), tr("Installing... Enter your password in the dialog."), true);

    auto *process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::readyReadStandardOutput, this,
            [this, process]() { appendLog(process->readAllStandardOutput()); });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        fail(tr("pkexec could not be started."));
    });
    connect(process, &QProcess::finished, this, [this, process](int exitCode, QProcess::ExitStatus status) {
        appendLog(process->readAllStandardOutput());
        process->deleteLater();
        if (status == QProcess::NormalExit && exitCode == 0) {
            set(QStringLiteral("done"), tr("Updated. Restart VirtuRun to use the new version."), false);
        } else if (exitCode == 126 || exitCode == 127) { // pkexec: dialog cancelled or refused
            fail(tr("The install was cancelled or not authorized. The new package is ready in %1/out.").arg(m_dir));
        } else {
            fail(tr("The install failed. The last lines of its output are below."));
        }
    });
    process->start(QStringLiteral("pkexec"),
                   {QStringLiteral("pacman"), QStringLiteral("-U"), QStringLiteral("--noconfirm"), package});
}

// Keeps the last lines of the output, and shows makepkg's own step lines ("==> ...") as the message.
void Updater::appendLog(const QByteArray &data)
{
    const QString text = QString::fromUtf8(data);
    const QStringList lines = text.split(QRegularExpression(QStringLiteral("[\r\n]")), Qt::SkipEmptyParts);
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty())
            continue;
        m_log.append(line);
        if (line.startsWith(QLatin1String("==> ")) && m_state == QLatin1String("building"))
            m_message = line.mid(4);
    }
    while (m_log.size() > kLogLines)
        m_log.removeFirst();
    emit changed();
}

void Updater::restart()
{
    // After an update the installed program is the new one; a dev build restarts itself.
    const QString installedPath = QStringLiteral("/usr/bin/virturun");
    const QString target = (m_state == QLatin1String("done") && QFile::exists(installedPath)) ? installedPath : m_exe;
    // The new copy starts after a second, when this one has quit (only one tray icon at a time).
    QProcess::startDetached(QStringLiteral("/bin/sh"),
                            {QStringLiteral("-c"), QStringLiteral("sleep 1; exec \"$0\""), target});
    QCoreApplication::quit();
}
