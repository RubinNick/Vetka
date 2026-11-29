#include "core/Author.h"

#include <QtTest>

using namespace vetka;

namespace {

struct Run
{
    int exitCode = -1;
    QString out;
};

// Runs git with its own empty "global" settings file, so the test never touches the real one.
Run git(const QString &folder, const QString &globalFile, const QStringList &args)
{
    QProcess process;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("GIT_CONFIG_GLOBAL"), globalFile);
    environment.insert(QStringLiteral("GIT_CONFIG_NOSYSTEM"), QStringLiteral("1"));
    process.setProcessEnvironment(environment);
    process.setWorkingDirectory(folder);
    process.start(QStandardPaths::findExecutable(QStringLiteral("git")), args);
    Run run;
    if (process.waitForFinished(30000))
        run.exitCode = process.exitCode();
    run.out = QString::fromUtf8(process.readAllStandardOutput());
    return run;
}

} // namespace

class AuthorTest : public QObject {
    Q_OBJECT

private slots:
    void display()
    {
        QCOMPARE((Author{QStringLiteral("Alex Kim"), QStringLiteral("alex@example.com")}).display(),
                 QStringLiteral("Alex Kim <alex@example.com>"));
        QCOMPARE((Author{QStringLiteral("Alex Kim"), QString()}).display(), QStringLiteral("Alex Kim"));
        QVERIFY(Author().isEmpty());
    }

    void parsesScopes()
    {
        const AuthorSettings settings = parseAuthorSettings(QStringLiteral(
            "system\tuser.name Machine\n"
            "global\tuser.name Alex Kim\n"
            "global\tuser.email alex@home.example\n"
            "local\tuser.email alex@work.example\n"
            "command\tuser.name Ignored\n"));
        QCOMPARE(settings.global.name, QStringLiteral("Alex Kim"));
        QCOMPARE(settings.global.email, QStringLiteral("alex@home.example"));
        QVERIFY(settings.usesRepositoryAuthor());
        QCOMPARE(settings.repository.name, QString());
        // Git mixes the two: the name from the default, the email from the repository.
        QCOMPARE(settings.effective().display(), QStringLiteral("Alex Kim <alex@work.example>"));
    }

    void nothingSet()
    {
        const AuthorSettings settings = parseAuthorSettings(QString());
        QVERIFY(!settings.usesRepositoryAuthor());
        QVERIFY(settings.effective().isEmpty());
    }

    // The real thing: store with git, read back with git, and look at a commit.
    void savesAndReadsWithGit()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const QString repo = folder.filePath(QStringLiteral("repo"));
        const QString globalFile = folder.filePath(QStringLiteral("global.gitconfig"));
        QVERIFY(QDir().mkpath(repo));
        QCOMPARE(git(repo, globalFile, {QStringLiteral("init"), QStringLiteral("-q")}).exitCode, 0);

        const auto save = [&](bool perRepository, const Author &author) {
            for (const QStringList &args : saveAuthorArguments(perRepository, author)) {
                const Run run = git(repo, globalFile, args);
                QVERIFY2(run.exitCode == 0 || mayFail(args), qPrintable(args.join(QLatin1Char(' '))));
            }
        };
        const auto read = [&] {
            return parseAuthorSettings(git(repo, globalFile, authorSettingsArguments()).out);
        };

        const Author home{QStringLiteral("Alex Kim"), QStringLiteral("alex@home.example")};
        const Author work{QStringLiteral("Alexander Kim (ACME)"), QStringLiteral("a.kim@acme.example")};

        save(false, home);
        AuthorSettings settings = read();
        QCOMPARE(settings.global, home);
        QVERIFY(!settings.usesRepositoryAuthor());
        QCOMPARE(settings.effective(), home);

        save(true, work);
        settings = read();
        QCOMPARE(settings.global, home);
        QCOMPARE(settings.repository, work);
        QCOMPARE(settings.effective(), work);

        QCOMPARE(git(repo, globalFile,
                     {QStringLiteral("commit"), QStringLiteral("--allow-empty"), QStringLiteral("-q"),
                      QStringLiteral("-m"), QStringLiteral("first")})
                     .exitCode,
                 0);
        QCOMPARE(git(repo, globalFile, {QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--format=%an <%ae>")})
                     .out.trimmed(),
                 work.display());

        // Back to the default: the repository's own author disappears.
        save(false, home);
        settings = read();
        QVERIFY(!settings.usesRepositoryAuthor());
        QCOMPARE(settings.effective(), home);
    }
};

QTEST_GUILESS_MAIN(AuthorTest)
#include "tst_author.moc"
