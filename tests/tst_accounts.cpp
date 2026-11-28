#include "core/Accounts.h"
#include "core/GitExecutable.h"

#include <QNetworkRequest>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using namespace vetka;

namespace {

Account alice()
{
    Account account;
    account.kind = Account::Kind::GitHub;
    account.host = QStringLiteral("https://github.com");
    account.username = QStringLiteral("alice");
    account.name = QStringLiteral("Alice Example");
    return account;
}

// Lets the tests write JSON with single quotes, which is easier to read inside C++ strings.
QByteArray json(const char *text)
{
    return QByteArray(text).replace('\'', '"');
}

} // namespace

class AccountsTest : public QObject {
    Q_OBJECT
private slots:
    void normalizesHosts()
    {
        QCOMPARE(Account::normalizeHost(QStringLiteral(" GitHub.com/ ")), QStringLiteral("https://github.com"));
        QCOMPARE(Account::normalizeHost(QStringLiteral("HTTPS://gitlab.example.com/team/x")),
                 QStringLiteral("https://gitlab.example.com"));
        QCOMPARE(Account::normalizeHost(QStringLiteral("http://localhost:8080")), QStringLiteral("http://localhost:8080"));
        QVERIFY(Account::normalizeHost(QString()).isEmpty());
    }

    void storeRemembersAccountsButNoSecrets()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("nested/accounts.json");
        {
            AccountStore store(path);
            QSignalSpy spy(&store, &AccountStore::changed);
            store.add(alice());
            Account work = alice();
            work.username = QStringLiteral("alice-work");
            store.add(work);
            Account renamed = alice();
            renamed.name = QStringLiteral("Alice E.");
            store.add(renamed); // same user and host: replaces, does not duplicate
            QCOMPARE(store.accounts().size(), 2);
            QCOMPARE(spy.count(), 3);
        }
        AccountStore again(path);
        QCOMPARE(again.accounts().size(), 2);
        QCOMPARE(again.accounts().at(0).name, QStringLiteral("Alice E."));
        again.remove(alice().id());
        QCOMPARE(again.accounts().size(), 1);
        QCOMPARE(again.accounts().at(0).username, QStringLiteral("alice-work"));

        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(!file.readAll().contains("password"));
    }

    void describesCredentialsForGit()
    {
        QCOMPARE(GitCredentials::describe(alice(), QStringLiteral("s3cret")),
                 QByteArray("protocol=https\nhost=github.com\nusername=alice\npassword=s3cret\n\n"));
        Account local = alice();
        local.host = QStringLiteral("http://localhost:8080");
        QCOMPARE(GitCredentials::describe(local), QByteArray("protocol=http\nhost=localhost:8080\nusername=alice\n\n"));
        QCOMPARE(GitCredentials::parsePassword("protocol=https\nhost=github.com\nusername=alice\npassword=abc=def\n"),
                 QStringLiteral("abc=def"));
        QVERIFY(GitCredentials::parsePassword("protocol=https\n").isEmpty());
    }

    void tokenRoundTripThroughGit()
    {
        const auto git = GitExecutable::locate();
        if (!git)
            QSKIP("git is not installed here");
        // A private git configuration that keeps credentials in a file inside a temporary folder,
        // so the test never touches the real password store.
        QTemporaryDir dir;
        const QString config = dir.filePath("gitconfig");
        const QString storeFile = QDir::fromNativeSeparators(dir.filePath("credentials"));
        QFile file(config);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[credential]\n\thelper = store --file=\"" + storeFile.toUtf8() + "\"\n");
        file.close();
        qputenv("GIT_CONFIG_GLOBAL", config.toLocal8Bit());
        qputenv("GIT_CONFIG_NOSYSTEM", "1");

        const GitCredentials credentials(git->path);
        QVERIFY(credentials.helperConfigured());
        Account work = alice();
        work.username = QStringLiteral("alice-work");

        QVERIFY(credentials.token(alice()).isEmpty());
        QVERIFY(credentials.store(alice(), QStringLiteral("token-one")));
        QVERIFY(credentials.store(work, QStringLiteral("token-two")));
        // Two accounts on the same host keep their own tokens.
        QCOMPARE(credentials.token(alice()), QStringLiteral("token-one"));
        QCOMPARE(credentials.token(work), QStringLiteral("token-two"));
        credentials.erase(alice());
        QVERIFY(credentials.token(alice()).isEmpty());
        QCOMPARE(credentials.token(work), QStringLiteral("token-two"));

        qunsetenv("GIT_CONFIG_GLOBAL");
        qunsetenv("GIT_CONFIG_NOSYSTEM");
    }

    void sendsTheRightSignIn()
    {
        QNetworkRequest bearer;
        hosting::authorize(bearer, alice(), QStringLiteral("tok"));
        QCOMPARE(bearer.rawHeader("Authorization"), QByteArray("Bearer tok"));

        // Bitbucket wants the sign-in name and the secret together, base64-encoded.
        Account carol;
        carol.kind = Account::Kind::Bitbucket;
        carol.host = QStringLiteral("https://bitbucket.org");
        carol.username = QStringLiteral("carol");
        carol.apiLogin = QStringLiteral("carol@example.com");
        QNetworkRequest basic;
        hosting::authorize(basic, carol, QStringLiteral("tok"));
        QCOMPARE(basic.rawHeader("Authorization"), QByteArray("Basic ") + QByteArray("carol@example.com:tok").toBase64());
    }

    void knowsTheApiAddresses()
    {
        QCOMPARE(hosting::userUrl(Account::Kind::GitHub, QStringLiteral("https://github.com")).toString(),
                 QStringLiteral("https://api.github.com/user"));
        QCOMPARE(hosting::userUrl(Account::Kind::GitHub, QStringLiteral("https://git.example.com")).toString(),
                 QStringLiteral("https://git.example.com/api/v3/user"));
        QCOMPARE(hosting::userUrl(Account::Kind::GitLab, QStringLiteral("https://gitlab.com")).toString(),
                 QStringLiteral("https://gitlab.com/api/v4/user"));
        QVERIFY(hosting::reposUrl(Account::Kind::GitLab, QStringLiteral("https://gitlab.com")).toString().contains("membership=true"));
        QCOMPARE(hosting::userUrl(Account::Kind::Bitbucket, QStringLiteral("https://bitbucket.org")).toString(),
                 QStringLiteral("https://api.bitbucket.org/2.0/user"));
        QVERIFY(hosting::reposUrl(Account::Kind::Bitbucket, QStringLiteral("https://bitbucket.org")).toString().contains("role=member"));
        QVERIFY(!hosting::supportsApi(Account::Kind::Other));
    }

    void parsesHostAnswers()
    {
        QString username, name;
        QVERIFY(hosting::parseUser(Account::Kind::GitHub, json("{'login':'alice','name':'Alice Example'}"), &username, &name));
        QCOMPARE(username, QStringLiteral("alice"));
        QCOMPARE(name, QStringLiteral("Alice Example"));
        QVERIFY(hosting::parseUser(Account::Kind::GitLab, json("{'username':'bob','name':null}"), &username, &name));
        QCOMPARE(username, QStringLiteral("bob"));
        QVERIFY(name.isEmpty());
        QVERIFY(!hosting::parseUser(Account::Kind::GitHub, json("{'message':'Bad credentials'}"), &username, &name));

        const QList<RemoteRepo> github = hosting::parseRepos(Account::Kind::GitHub,
            json("[{'full_name':'alice/app','clone_url':'https://github.com/alice/app.git','ssh_url':'git@github.com:alice/app.git','description':null,'private':true},{'oops':1}]"));
        QCOMPARE(github.size(), 1);
        QCOMPARE(github.at(0).fullName, QStringLiteral("alice/app"));
        QVERIFY(github.at(0).isPrivate);
        QVERIFY(github.at(0).description.isEmpty());

        const QList<RemoteRepo> gitlab = hosting::parseRepos(Account::Kind::GitLab,
            json("[{'path_with_namespace':'team/site','http_url_to_repo':'https://gitlab.com/team/site.git','ssh_url_to_repo':'git@gitlab.com:team/site.git','description':'Web site','visibility':'public'}]"));
        QCOMPARE(gitlab.size(), 1);
        QCOMPARE(gitlab.at(0).cloneUrl, QStringLiteral("https://gitlab.com/team/site.git"));
        QVERIFY(!gitlab.at(0).isPrivate);
        QVERIFY(hosting::parseRepos(Account::Kind::GitHub, json("{'message':'Bad credentials'}")).isEmpty());

        QVERIFY(hosting::parseUser(Account::Kind::Bitbucket, json("{'username':'carol','display_name':'Carol C'}"), &username, &name));
        QCOMPARE(username, QStringLiteral("carol"));
        QCOMPARE(name, QStringLiteral("Carol C"));
        const QList<RemoteRepo> bitbucket = hosting::parseRepos(Account::Kind::Bitbucket,
            json("{'values':[{'full_name':'team/api','description':'Service','is_private':true,'links':{'clone':["
                 "{'name':'https','href':'https://carol@bitbucket.org/team/api.git'},"
                 "{'name':'ssh','href':'git@bitbucket.org:team/api.git'}]}}]}"));
        QCOMPARE(bitbucket.size(), 1);
        QCOMPARE(bitbucket.at(0).fullName, QStringLiteral("team/api"));
        QCOMPARE(bitbucket.at(0).cloneUrl, QStringLiteral("https://bitbucket.org/team/api.git")); // user name removed
        QCOMPARE(bitbucket.at(0).sshUrl, QStringLiteral("git@bitbucket.org:team/api.git"));
        QVERIFY(bitbucket.at(0).isPrivate);
    }
};

QTEST_GUILESS_MAIN(AccountsTest)
#include "tst_accounts.moc"
