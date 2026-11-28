#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

class QNetworkRequest;

namespace vetka {

// A sign-in at a hosting service. The secret token is NOT kept here: it lives in the password
// store of the operating system, through git's own credential helper.
struct Account {
    enum class Kind { GitHub, GitLab, Bitbucket, Other };
    Kind kind = Kind::GitHub;
    QString host;     // "https://github.com", without a slash at the end
    QString username; // the login name at the host
    QString name;     // the person's display name, when the host told us
    // Bitbucket only: the name used to sign in to its web API. With an API token that is the
    // Atlassian e-mail address, which differs from the Bitbucket user name git uses.
    QString apiLogin;

    QString id() const { return username + QLatin1Char('@') + host; }
    QString label() const; // "alice at github.com"
    static QString kindToString(Kind kind);
    static Kind kindFromString(const QString &text);
    // Makes "github.com/" or "HTTPS://GitHub.com" into "https://github.com".
    static QString normalizeHost(const QString &text);
};

// The list of accounts, saved as a small JSON file next to the repository list.
class AccountStore : public QObject {
    Q_OBJECT
public:
    explicit AccountStore(const QString &filePath, QObject *parent = nullptr);
    static QString defaultFilePath();

    QList<Account> accounts() const { return m_accounts; }
    // Adds the account, or replaces the one with the same user and host.
    void add(const Account &account);
    void remove(const QString &id);

signals:
    void changed();

private:
    void load();
    void save() const;

    QString m_filePath;
    QList<Account> m_accounts;
};

// Stores and reads tokens with "git credential", so git itself finds them when it pushes or
// pulls, and they end up in Windows Credential Manager, the macOS Keychain or the Linux keyring.
class GitCredentials {
public:
    explicit GitCredentials(const QString &gitPath) : m_gitPath(gitPath) {}

    // True when git has a credential helper set up. Without one nothing can be remembered.
    bool helperConfigured() const { return !helper().isEmpty(); }
    // The helper's name as git knows it, for example "manager", "osxkeychain" or "store".
    QString helper() const;
    bool store(const Account &account, const QString &token, QString *error = nullptr) const;
    // Empty when nothing is stored for the account.
    QString token(const Account &account) const;
    void erase(const Account &account) const;

    // The text "git credential" expects on its input.
    static QByteArray describe(const Account &account, const QString &token = QString());
    static QString parsePassword(const QByteArray &fillOutput);

private:
    bool run(const QString &action, const QByteArray &input, QByteArray *output, QString *error) const;

    QString m_gitPath;
};

// A repository listed by a hosting service.
struct RemoteRepo {
    QString fullName; // "team/project"
    QString cloneUrl; // https
    QString sshUrl;
    QString description;
    bool isPrivate = false;
};

// What Vetka needs to know about the web APIs of GitHub, GitLab and Bitbucket Cloud.
namespace hosting {

bool supportsApi(Account::Kind kind);
QUrl apiBase(Account::Kind kind, const QString &host);
QUrl userUrl(Account::Kind kind, const QString &host);
QUrl reposUrl(Account::Kind kind, const QString &host);
void authorize(QNetworkRequest &request, const Account &account, const QString &token);
// Reads the answer of userUrl(); false when it is not what the host should send.
bool parseUser(Account::Kind kind, const QByteArray &json, QString *username, QString *name);
QList<RemoteRepo> parseRepos(Account::Kind kind, const QByteArray &json);

} // namespace hosting

} // namespace vetka
