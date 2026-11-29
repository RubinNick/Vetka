#include "core/GitFlow.h"

#include <QtTest>

using namespace vetka;

namespace {

struct Run
{
    int exitCode = -1;
    QByteArray out;
};

Run git(const QString &folder, const QStringList &args)
{
    QProcess process;
    process.setWorkingDirectory(folder);
    process.start(QStandardPaths::findExecutable(QStringLiteral("git")),
                  QStringList{QStringLiteral("-c"), QStringLiteral("user.name=T"), QStringLiteral("-c"),
                              QStringLiteral("user.email=t@example.com")}
                      + args);
    Run run;
    if (process.waitForFinished(30000))
        run.exitCode = process.exitCode();
    run.out = process.readAllStandardOutput();
    return run;
}

void writeFile(const QString &path, const QByteArray &text)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text);
}

} // namespace

class GitFlowTest : public QObject {
    Q_OBJECT

private slots:
    void readsSettings()
    {
        FlowSettings settings = parseFlowSettings(QString());
        QVERIFY(!settings.configured);
        QCOMPARE(settings.featurePrefix, QStringLiteral("feature/"));

        settings = parseFlowSettings(QStringLiteral("gitflow.branch.master trunk\n"
                                                    "gitflow.branch.develop dev\n"
                                                    "gitflow.prefix.feature feat/\n"
                                                    "gitflow.prefix.versiontag v\n"));
        QVERIFY(settings.configured);
        QCOMPARE(settings.mainBranch, QStringLiteral("trunk"));
        QCOMPARE(settings.developBranch, QStringLiteral("dev"));
        QCOMPARE(settings.versionTagPrefix, QStringLiteral("v"));
        QCOMPARE(flowKind(settings, QStringLiteral("feat/login")), FlowKind::Feature);
        QCOMPARE(flowName(settings, QStringLiteral("feat/login")), QStringLiteral("login"));
        QCOMPARE(flowKind(settings, QStringLiteral("hotfix/1.0.1")), FlowKind::Hotfix);
        QCOMPARE(flowKind(settings, QStringLiteral("dev")), FlowKind::None);
        QCOMPARE(flowKind(settings, QStringLiteral("feat/")), FlowKind::None);
        QCOMPARE(flowBase(settings, FlowKind::Hotfix), QStringLiteral("trunk"));
        QCOMPARE(flowBase(settings, FlowKind::Release), QStringLiteral("dev"));
    }

    void checksNames()
    {
        QVERIFY(flowNameProblem(QStringLiteral("login-page")).isEmpty());
        QVERIFY(flowNameProblem(QStringLiteral("1.2.0")).isEmpty());
        QVERIFY(!flowNameProblem(QString()).isEmpty());
        QVERIFY(!flowNameProblem(QStringLiteral("two words")).isEmpty());
        QVERIFY(!flowNameProblem(QStringLiteral("a..b")).isEmpty());
        QVERIFY(!flowNameProblem(QStringLiteral("-x")).isEmpty());
    }

    // The real thing: a feature, a release and a hotfix from start to finish.
    void wholeFlowWithGit()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
            QSKIP("git is not installed");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString repo = dir.path();
        const auto run = [&](const QList<FlowStep> &steps) {
            for (const FlowStep &step : steps) {
                const Run result = git(repo, step.args);
                QVERIFY2(result.exitCode == 0 || step.mayBeDoneAlready, qPrintable(step.args.join(QLatin1Char(' '))));
            }
        };
        const auto text = [&](const QStringList &args) { return QString::fromUtf8(git(repo, args).out).trimmed(); };
        const auto branches = [&] {
            return text({QStringLiteral("branch"), QStringLiteral("--format=%(refname:short)")}).split(QLatin1Char('\n'));
        };
        const auto commit = [&](const QString &file, const QString &message) {
            writeFile(repo + QLatin1Char('/') + file, message.toUtf8() + "\n");
            git(repo, {QStringLiteral("add"), QStringLiteral("-A")});
            QCOMPARE(git(repo, {QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), message}).exitCode, 0);
        };
        const auto current = [&] { return text({QStringLiteral("branch"), QStringLiteral("--show-current")}); };

        git(repo, {QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main")});
        commit(QStringLiteral("a.txt"), QStringLiteral("first"));

        // Setup stores the settings and creates "develop".
        FlowSettings wanted;
        wanted.versionTagPrefix = QStringLiteral("v");
        run(setupSteps(wanted, branches()));
        const FlowSettings settings = parseFlowSettings(text(flowSettingsArguments()));
        QVERIFY(settings.configured);
        QCOMPARE(settings.versionTagPrefix, QStringLiteral("v"));
        QVERIFY(branches().contains(QStringLiteral("develop")));

        // Feature: starts from develop, ends as a merge commit on develop, branch gone.
        run(startSteps(settings, FlowKind::Feature, QStringLiteral("login")));
        QCOMPARE(current(), QStringLiteral("feature/login"));
        commit(QStringLiteral("login.txt"), QStringLiteral("add login"));
        run(finishSteps(settings, QStringLiteral("feature/login"), FinishOptions()));
        QCOMPARE(current(), QStringLiteral("develop"));
        QVERIFY(!branches().contains(QStringLiteral("feature/login")));
        QVERIFY(QFile::exists(repo + QStringLiteral("/login.txt")));
        QCOMPARE(text({QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--format=%P")}).split(QLatin1Char(' ')).size(), 2);

        // Release: lands on main and develop, and main gets the tag.
        run(startSteps(settings, FlowKind::Release, QStringLiteral("1.0")));
        commit(QStringLiteral("version.txt"), QStringLiteral("version 1.0"));
        FinishOptions keep;
        keep.deleteBranch = false;
        const QList<FlowStep> release = finishSteps(settings, QStringLiteral("release/1.0"), keep);
        run(release);
        QCOMPARE(current(), QStringLiteral("develop"));
        QVERIFY(QFile::exists(repo + QStringLiteral("/version.txt")));
        QCOMPARE(text({QStringLiteral("tag"), QStringLiteral("--merged"), QStringLiteral("main")}), QStringLiteral("v1.0"));
        QVERIFY(text({QStringLiteral("log"), QStringLiteral("--format=%s"), QStringLiteral("main")}).contains(QLatin1String("version 1.0")));
        QVERIFY(branches().contains(QStringLiteral("release/1.0")));
        // Finishing again after an interruption must not fail on what is already done.
        run(release);

        // Hotfix: starts from main.
        run(startSteps(settings, FlowKind::Hotfix, QStringLiteral("1.0.1")));
        QVERIFY(!QFile::exists(repo + QStringLiteral("/hotfix.txt")));
        commit(QStringLiteral("hotfix.txt"), QStringLiteral("fix"));
        run(finishSteps(settings, QStringLiteral("hotfix/1.0.1"), FinishOptions()));
        QVERIFY(!branches().contains(QStringLiteral("hotfix/1.0.1")));
        QVERIFY(text({QStringLiteral("tag")}).contains(QLatin1String("v1.0.1")));
        QVERIFY(text({QStringLiteral("log"), QStringLiteral("--format=%s"), QStringLiteral("main")}).contains(QLatin1String("fix")));
        QVERIFY(text({QStringLiteral("log"), QStringLiteral("--format=%s"), QStringLiteral("develop")}).contains(QLatin1String("fix")));
    }
};

QTEST_GUILESS_MAIN(GitFlowTest)
#include "tst_gitflow.moc"
