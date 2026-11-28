#include "Accounts.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>
#include <QProcess>
#include <QSaveFile>
#include <QStandardPaths>

namespace vetka {

QString Account::label() const
{
    return QStringLiteral("%1 @ %2").arg(username, QUrl(host).host());
}

QString Account::kindToString(Kind kind)
{
    switch (kind) {
    case Kind::GitLab: return QStringLiteral("gitlab");
    case Kind::Bitbucket: return QStringLiteral("bitbucket");
    case Kind::Other: return QStringLiteral("other");
    case Kind::GitHub: break;
    }
    return QStringLiteral("github");
}

Account::Kind Account::kindFromString(const QString &text)
{
    if (text == QLatin1String("gitlab"))
        return Kind::GitLab;
    if (text == QLatin1String("bitbucket"))
        return Kind::Bitbucket;
    if (text == QLatin1String("other"))
        return Kind::Other;
    return Kind::GitHub;
}

QString Account::normalizeHost(const QString &text)
{
    QString host = text.trimmed();
    if (host.isEmpty())
        return host;
    if (!host.contains(QLatin1String("://")))
        host.prepend(QLatin1String("https://"));
    const QUrl url(host);
    QString clean = url.scheme().toLower() + QLatin1String("://") + url.host().toLower();
    if (url.port() > 0)
        clean += QLatin1Char(':') + QString::number(url.port());
    return clean;
}

// --- AccountStore -------------------------------------------------------------------------------

AccountStore::AccountStore(const QString &filePath, QObject *parent) : QObject(parent), m_filePath(filePath)
{
    load();
}

QString AccountStore::defaultFilePath()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return QDir(folder).filePath(QStringLiteral("accounts.json"));
}

void AccountStore::add(const Account &account)
{
    for (Account &existing : m_accounts) {
        if (existing.id() == account.id()) {
            existing = account;
            save();
            emit changed();
            return;
        }
    }
    m_accounts.append(account);
    save();
    emit changed();
}

void AccountStore::remove(const QString &id)
{
    for (qsizetype i = 0; i < m_accounts.size(); ++i) {
        if (m_accounts.at(i).id() == id) {
            m_accounts.removeAt(i);
            save();
            emit changed();
            return;
        }
    }
}

void AccountStore::load()
{
    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonArray list = QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String("accounts")).toArray();
    for (const QJsonValue &entry : list) {
        const QJsonObject object = entry.toObject();
        Account account;
        account.kind = Account::kindFromString(object.value(QLatin1String("kind")).toString());
        account.host = Account::normalizeHost(object.value(QLatin1String("host")).toString());
        account.username = object.value(QLatin1String("username")).toString();
        account.name = object.value(QLatin1String("name")).toString();
        account.apiLogin = object.value(QLatin1String("apiLogin")).toString();
        if (!account.host.isEmpty() && !account.username.isEmpty())
            m_accounts.append(account);
    }
}

void AccountStore::save() const
{
    QJsonArray list;
    for (const Account &account : m_accounts) {
        list.append(QJsonObject{{QStringLiteral("kind"), Account::kindToString(account.kind)},
                                {QStringLiteral("host"), account.host},
                                {QStringLiteral("username"), account.username},
                                {QStringLiteral("name"), account.name},
                                {QStringLiteral("apiLogin"), account.apiLogin}});
    }
    QDir().mkpath(QFileInfo(m_filePath).absolutePath());
    // QSaveFile writes to a temporary file first, so a crash cannot leave half a list behind.
    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(QJsonObject{{QStringLiteral("version"), 1}, {QStringLiteral("accounts"), list}}).toJson());
    file.commit();
}

// --- GitCredentials -----------------------------------------------------------------------------

QByteArray GitCredentials::describe(const Account &account, const QString &token)
{
    const QUrl url(account.host);
    QString host = url.host();
    if (url.port() > 0)
        host += QLatin1Char(':') + QString::number(url.port());
    QByteArray text;
    text += "protocol=" + url.scheme().toUtf8() + '\n';
    text += "host=" + host.toUtf8() + '\n';
    text += "username=" + account.username.toUtf8() + '\n';
    if (!token.isEmpty())
        text += "password=" + token.toUtf8() + '\n';
    text += '\n'; // an empty line ends the description
    return text;
}

QString GitCredentials::parsePassword(const QByteArray &fillOutput)
{
    const QList<QByteArray> lines = fillOutput.split('\n');
    for (const QByteArray &line : lines) {
        if (line.startsWith("password="))
            return QString::fromUtf8(line.mid(9)).trimmed();
    }
    return QString();
}

bool GitCredentials::run(const QString &action, const QByteArray &input, QByteArray *output, QString *error) const
{
    if (m_gitPath.isEmpty())
        return false;
    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // Never ask the user here: when nothing is stored, the answer is simply "nothing".
    env.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));
    env.insert(QStringLiteral("GIT_ASKPASS"), QString());
    env.remove(QStringLiteral("SSH_ASKPASS"));
    env.insert(QStringLiteral("GCM_INTERACTIVE"), QStringLiteral("never")); // Git Credential Manager
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    process.setProcessEnvironment(env);
    process.start(m_gitPath, {QStringLiteral("credential"), action});
    if (!process.waitForStarted(5000))
        return false;
    process.write(input);
    process.closeWriteChannel();
    if (!process.waitForFinished(15000)) {
        process.kill();
        process.waitForFinished(2000);
        return false;
    }
    if (output)
        *output = process.readAllStandardOutput();
    if (error)
        *error = QString::fromUtf8(process.readAllStandardError()).trimmed();
    return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
}

QString GitCredentials::helper() const
{
    if (m_gitPath.isEmpty())
        return QString();
    QProcess process;
    process.start(m_gitPath, {QStringLiteral("config"), QStringLiteral("--get-all"), QStringLiteral("credential.helper")});
    if (!process.waitForFinished(5000))
        return QString();
    // Several helpers may be listed, one per line; the last one is the one that stores.
    const QStringList lines = QString::fromUtf8(process.readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    return lines.isEmpty() ? QString() : lines.last().trimmed();
}

bool GitCredentials::store(const Account &account, const QString &token, QString *error) const
{
    return run(QStringLiteral("approve"), describe(account, token), nullptr, error);
}

QString GitCredentials::token(const Account &account) const
{
    QByteArray output;
    if (!run(QStringLiteral("fill"), describe(account), &output, nullptr))
        return QString();
    return parsePassword(output);
}

void GitCredentials::erase(const Account &account) const
{
    run(QStringLiteral("reject"), describe(account), nullptr, nullptr);
}

// --- Hosting APIs -------------------------------------------------------------------------------

namespace hosting {

bool supportsApi(Account::Kind kind)
{
    return kind != Account::Kind::Other;
}

QUrl apiBase(Account::Kind kind, const QString &host)
{
    if (kind == Account::Kind::GitLab)
        return QUrl(host + QStringLiteral("/api/v4"));
    if (kind == Account::Kind::Bitbucket) {
        // Bitbucket Cloud. (Bitbucket Data Center has a different API and is not supported yet.)
        if (QUrl(host).host() == QLatin1String("bitbucket.org"))
            return QUrl(QStringLiteral("https://api.bitbucket.org/2.0"));
        return QUrl(host + QStringLiteral("/2.0"));
    }
    // github.com has its API on a separate address; GitHub Enterprise has it under /api/v3.
    if (QUrl(host).host() == QLatin1String("github.com"))
        return QUrl(QStringLiteral("https://api.github.com"));
    return QUrl(host + QStringLiteral("/api/v3"));
}

QUrl userUrl(Account::Kind kind, const QString &host)
{
    return QUrl(apiBase(kind, host).toString() + QStringLiteral("/user"));
}

QUrl reposUrl(Account::Kind kind, const QString &host)
{
    const QString base = apiBase(kind, host).toString();
    if (kind == Account::Kind::GitLab)
        return QUrl(base + QStringLiteral("/projects?membership=true&per_page=100&order_by=last_activity_at"));
    if (kind == Account::Kind::Bitbucket)
        return QUrl(base + QStringLiteral("/repositories?role=member&pagelen=100&sort=-updated_on"));
    return QUrl(base + QStringLiteral("/user/repos?per_page=100&sort=pushed"));
}

void authorize(QNetworkRequest &request, const Account &account, const QString &token)
{
    if (account.kind == Account::Kind::Bitbucket) {
        const QString login = account.apiLogin.isEmpty() ? account.username : account.apiLogin;
        request.setRawHeader("Authorization", "Basic " + (login + QLatin1Char(':') + token).toUtf8().toBase64());
    } else {
        request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    }
    request.setRawHeader("Accept", "application/json");
    request.setRawHeader("User-Agent", "Vetka");
}

bool parseUser(Account::Kind kind, const QByteArray &json, QString *username, QString *name)
{
    const QJsonObject user = QJsonDocument::fromJson(json).object();
    const QString login = user.value(kind == Account::Kind::GitHub ? QLatin1String("login") : QLatin1String("username"))
                              .toString();
    if (login.isEmpty())
        return false;
    if (username)
        *username = login;
    if (name)
        *name = user.value(kind == Account::Kind::Bitbucket ? QLatin1String("display_name") : QLatin1String("name"))
                    .toString();
    return true;
}

QList<RemoteRepo> parseRepos(Account::Kind kind, const QByteArray &json)
{
    QList<RemoteRepo> repos;
    const QJsonDocument document = QJsonDocument::fromJson(json);
    // Bitbucket wraps the list in an object; the others send the list itself.
    const QJsonArray list = kind == Account::Kind::Bitbucket ? document.object().value(QLatin1String("values")).toArray()
                                                             : document.array();
    for (const QJsonValue &entry : list) {
        const QJsonObject object = entry.toObject();
        RemoteRepo repo;
        if (kind == Account::Kind::Bitbucket) {
            repo.fullName = object.value(QLatin1String("full_name")).toString();
            repo.isPrivate = object.value(QLatin1String("is_private")).toBool();
            const QJsonArray links = object.value(QLatin1String("links")).toObject().value(QLatin1String("clone")).toArray();
            for (const QJsonValue &link : links) {
                const QString href = link.toObject().value(QLatin1String("href")).toString();
                if (link.toObject().value(QLatin1String("name")).toString() == QLatin1String("ssh")) {
                    repo.sshUrl = href;
                } else {
                    // Bitbucket puts a user name into the address; the account decides that here.
                    QUrl url(href);
                    url.setUserInfo(QString());
                    repo.cloneUrl = url.toString();
                }
            }
        } else if (kind == Account::Kind::GitLab) {
            repo.fullName = object.value(QLatin1String("path_with_namespace")).toString();
            repo.cloneUrl = object.value(QLatin1String("http_url_to_repo")).toString();
            repo.sshUrl = object.value(QLatin1String("ssh_url_to_repo")).toString();
            repo.isPrivate = object.value(QLatin1String("visibility")).toString() != QLatin1String("public");
        } else {
            repo.fullName = object.value(QLatin1String("full_name")).toString();
            repo.cloneUrl = object.value(QLatin1String("clone_url")).toString();
            repo.sshUrl = object.value(QLatin1String("ssh_url")).toString();
            repo.isPrivate = object.value(QLatin1String("private")).toBool();
        }
        repo.description = object.value(QLatin1String("description")).toString();
        if (!repo.fullName.isEmpty())
            repos.append(repo);
    }
    return repos;
}

} // namespace hosting

} // namespace vetka
