#include "core/History.h"
#include "core/RebasePlan.h"

#include <QtTest>

using namespace vetka;

namespace {

QByteArray git(const QString &folder, const QStringList &args)
{
    QProcess process;
    process.setWorkingDirectory(folder);
    process.start(QStandardPaths::findExecutable(QStringLiteral("git")), args);
    if (!process.waitForFinished(60000) || process.exitCode() != 0)
        qWarning() << "git" << args << "failed:" << process.readAllStandardError();
    return process.readAllStandardOutput();
}

void writeFile(const QString &path, const QByteArray &text)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text);
}

RebaseStep step(RebaseAction action, const QString &id, const QString &message = QStringLiteral("m"),
                const QString &newMessage = QString())
{
    RebaseStep s;
    s.action = action;
    s.id = id;
    s.message = message;
    s.newMessage = newMessage;
    return s;
}

} // namespace

class RebasePlanTest : public QObject {
    Q_OBJECT
private slots:
    void findsProblems()
    {
        using A = RebaseAction;
        QCOMPARE(planProblem({step(A::Pick, "a"), step(A::Squash, "b")}), PlanProblem::None);
        QCOMPARE(planProblem({step(A::Squash, "a"), step(A::Pick, "b")}), PlanProblem::NothingToJoin);
        QCOMPARE(planProblem({step(A::Drop, "a"), step(A::Fixup, "b")}), PlanProblem::NothingToJoin);
        QCOMPARE(planProblem({step(A::Drop, "a")}), PlanProblem::NothingLeft);
        QCOMPARE(planProblem({step(A::Reword, "a", "m", "  ")}), PlanProblem::EmptyMessage);
        QCOMPARE(resultingCommits({step(A::Pick, "a"), step(A::Squash, "b"), step(A::Reword, "c", "m", "n"),
                                   step(A::Drop, "d"), step(A::Fixup, "e")}), 2);
    }

    void writesInstructions()
    {
        using A = RebaseAction;
        const RebaseScript script = buildRebaseScript(
            {step(A::Pick, "aaa", "First"), step(A::Squash, "bbb", "Second"), step(A::Fixup, "ccc", "Third"),
             step(A::Drop, "ddd"), step(A::Reword, "eee", "Old", "New"), step(A::Reword, "fff", "Same", "Same"),
             step(A::Pick, "ggg")},
            QStringLiteral("C:\\repo\\.git\\vetka-rebase"));
        QCOMPARE(script.todo,
                 QByteArray("pick aaa\nfixup bbb\nfixup ccc\ndrop ddd\n"
                            "exec git commit --amend -q -F 'C:/repo/.git/vetka-rebase/message-0.txt'\n"
                            "pick eee\n"
                            "exec git commit --amend -q -F 'C:/repo/.git/vetka-rebase/message-1.txt'\n"
                            "pick fff\npick ggg\n"));
        QCOMPARE(script.messages, QList<QByteArray>({"First\n\nSecond\n", "New\n"}));
    }

    // The whole way with git itself: list the commits, make a plan, run it, look at the result.
    void gitCarriesOutThePlan_data()
    {
        QTest::addColumn<bool>("fromRoot");
        QTest::newRow("from a later commit") << false;
        QTest::newRow("from the first commit") << true;
    }
    void gitCarriesOutThePlan()
    {
        QFETCH(bool, fromRoot);
        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
            QSKIP("git is not installed");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        // A folder name with a space and a quote, because real paths have them.
        const QString repo = dir.path() + QStringLiteral("/my repo's");
        QVERIFY(QDir().mkpath(repo));
        const QStringList me = {QStringLiteral("-c"), QStringLiteral("user.name=T"), QStringLiteral("-c"),
                                QStringLiteral("user.email=t@example.com")};
        const auto save = [&](const QString &file, const QString &message) {
            writeFile(repo + QLatin1Char('/') + file, file.toUtf8() + "\n");
            git(repo, {QStringLiteral("add"), QStringLiteral("-A")});
            git(repo, me + QStringList{QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), message});
        };
        git(repo, {QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main")});
        save(QStringLiteral("base.txt"), QStringLiteral("base"));
        save(QStringLiteral("one.txt"), QStringLiteral("one\n\nBody of one."));
        save(QStringLiteral("two.txt"), QStringLiteral("two"));
        save(QStringLiteral("three.txt"), QStringLiteral("three"));
        save(QStringLiteral("four.txt"), QStringLiteral("four"));
        save(QStringLiteral("five.txt"), QStringLiteral("five"));

        // What the app does when the user picks "rebase interactively from here".
        const QList<Commit> all = parseLog(git(repo, rebaseCandidatesArguments(QString(), true)));
        QCOMPARE(all.size(), 6);
        const QString firstId = fromRoot ? all.at(0).id : all.at(1).id;
        const QList<Commit> commits = parseLog(git(repo, rebaseCandidatesArguments(firstId, fromRoot)));
        const QHash<QString, QString> messages = parseMessages(git(repo, rebaseMessagesArguments(firstId, fromRoot)));
        QCOMPARE(commits.size(), fromRoot ? 6 : 5);
        QCOMPARE(commits.first().id, firstId);
        QList<RebaseStep> steps;
        for (const Commit &c : commits) {
            RebaseStep s;
            s.id = c.id;
            s.subject = c.subject;
            s.message = messages.value(c.id);
            steps.append(s);
        }
        const int o = fromRoot ? 1 : 0; // where "one" is in the list
        QCOMPARE(steps.at(o).message, QStringLiteral("one\n\nBody of one."));

        // Plan: one <- squash two; five moved up and reworded; drop three; four stays.
        steps[o + 1].action = RebaseAction::Squash;
        steps[o + 2].action = RebaseAction::Drop;
        RebaseStep five = steps.takeAt(o + 4);
        five.action = RebaseAction::Reword;
        five.newMessage = QStringLiteral("five, renamed\n\nWith \"quotes\" and a 'tick'.");
        steps.insert(o + 2, five);
        QCOMPARE(planProblem(steps), PlanProblem::None);

        const QString folder = repo + QStringLiteral("/.git/vetka-rebase");
        const RebaseScript script = buildRebaseScript(steps, folder);
        writeFile(folder + QStringLiteral("/todo"), script.todo);
        for (int i = 0; i < script.messages.size(); ++i)
            writeFile(rebaseMessageFile(folder, i), script.messages.at(i));
        git(repo, me + interactiveRebaseArguments(firstId, fromRoot, folder + QStringLiteral("/todo")));

        const QStringList subjects = QString::fromUtf8(git(repo, {QStringLiteral("log"), QStringLiteral("--reverse"),
                                                                 QStringLiteral("--format=%s")}))
                                         .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QCOMPARE(subjects, QStringList({QStringLiteral("base"), QStringLiteral("one"),
                                        QStringLiteral("five, renamed"), QStringLiteral("four")}));
        QCOMPARE(QString::fromUtf8(git(repo, {QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--format=%B"),
                                              QStringLiteral("HEAD~2")})).trimmed(),
                 QStringLiteral("one\n\nBody of one.\n\ntwo"));
        QCOMPARE(QString::fromUtf8(git(repo, {QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--format=%B"),
                                              QStringLiteral("HEAD~1")})).trimmed(),
                 QStringLiteral("five, renamed\n\nWith \"quotes\" and a 'tick'."));
        QVERIFY(QFile::exists(repo + QStringLiteral("/two.txt")));   // squashed in
        QVERIFY(!QFile::exists(repo + QStringLiteral("/three.txt"))); // dropped
        QVERIFY(QFile::exists(repo + QStringLiteral("/five.txt")));
        QCOMPARE(git(repo, {QStringLiteral("status"), QStringLiteral("--porcelain")}), QByteArray());
    }
};

QTEST_GUILESS_MAIN(RebasePlanTest)
#include "tst_rebaseplan.moc"
