#include "core/FileHistory.h"

#include <QtTest>

using namespace vetka;

namespace {

QByteArray git(const QString &folder, const QStringList &args)
{
    QProcess process;
    process.setWorkingDirectory(folder);
    process.start(QStandardPaths::findExecutable(QStringLiteral("git")), args);
    if (!process.waitForFinished(30000) || process.exitCode() != 0)
        qWarning() << "git" << args << "failed:" << process.readAllStandardError();
    return process.readAllStandardOutput();
}

void writeFile(const QString &path, const QByteArray &text)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text);
}

} // namespace

class FileHistoryTest : public QObject {
    Q_OBJECT

private slots:
    void parsesHistoryText()
    {
        const QByteArray output = "\x1e" "aaaa\x1f" "Alex Kim\x1f" "1700000000\x1f" "Change it\x1f\n\nM\tsrc/new name.cpp\n"
                                  "\x1e" "bbbb\x1f" "Maria\x1f" "1600000000\x1f" "Move it\x1f\n\nR096\tsrc/old.cpp\tsrc/new name.cpp\n";
        const QList<FileCommit> commits = parseFileHistory(output);
        QCOMPARE(commits.size(), 2);
        QCOMPARE(commits.at(0).id, QStringLiteral("aaaa"));
        QCOMPARE(commits.at(0).author, QStringLiteral("Alex Kim"));
        QCOMPARE(commits.at(0).time, qint64(1700000000));
        QCOMPARE(commits.at(0).path, QStringLiteral("src/new name.cpp"));
        QVERIFY(commits.at(0).oldPath.isEmpty());
        QCOMPARE(commits.at(1).oldPath, QStringLiteral("src/old.cpp"));
        QCOMPARE(commits.at(1).path, QStringLiteral("src/new name.cpp"));
        QVERIFY(parseFileHistory(QByteArray()).isEmpty());
    }

    // The real thing: a file that is changed, renamed and changed again.
    void followsAFileWithGit_data()
    {
        QTest::addColumn<QByteArray>("lineEnd");
        QTest::newRow("unix line ends") << QByteArray("\n");
        QTest::newRow("windows line ends") << QByteArray("\r\n");
    }
    void followsAFileWithGit()
    {
        QFETCH(QByteArray, lineEnd);
        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
            QSKIP("git is not installed");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString repo = dir.path();
        const auto commit = [&](const QString &author, const QString &message) {
            git(repo, {QStringLiteral("add"), QStringLiteral("-A")});
            git(repo, {QStringLiteral("-c"), QStringLiteral("user.name=") + author, QStringLiteral("-c"),
                       QStringLiteral("user.email=t@example.com"), QStringLiteral("commit"), QStringLiteral("-q"),
                       QStringLiteral("-m"), message});
        };
        const auto text = [&](const QList<QByteArray> &lines) { return lines.join(lineEnd) + lineEnd; };
        git(repo, {QStringLiteral("init"), QStringLiteral("-q")});
        git(repo, {QStringLiteral("config"), QStringLiteral("core.autocrlf"), QStringLiteral("false")});

        const QList<QByteArray> start = {"one", "two", "three", "four", "five", "six", "seven", "eight"};
        writeFile(repo + QStringLiteral("/old.txt"), text(start));
        writeFile(repo + QStringLiteral("/other.txt"), "x\n");
        commit(QStringLiteral("Alex"), QStringLiteral("first"));
        writeFile(repo + QStringLiteral("/other.txt"), "y\n");
        commit(QStringLiteral("Alex"), QStringLiteral("only the other file"));
        git(repo, {QStringLiteral("mv"), QStringLiteral("old.txt"), QStringLiteral("new name.txt")});
        commit(QStringLiteral("Maria"), QStringLiteral("rename"));
        QList<QByteArray> changed = start;
        changed[2] = "THREE";
        writeFile(repo + QStringLiteral("/new name.txt"), text(changed));
        commit(QStringLiteral("Maria"), QStringLiteral("change three"));

        // History: three commits touched the file, the one in between did not.
        const QList<FileCommit> history =
            parseFileHistory(git(repo, fileHistoryArguments(QStringLiteral("new name.txt"), 100)));
        QCOMPARE(history.size(), 3);
        QCOMPARE(history.at(0).subject, QStringLiteral("change three"));
        QCOMPARE(history.at(0).author, QStringLiteral("Maria"));
        QCOMPARE(history.at(0).path, QStringLiteral("new name.txt"));
        QCOMPARE(history.at(1).subject, QStringLiteral("rename"));
        QCOMPARE(history.at(1).oldPath, QStringLiteral("old.txt"));
        QCOMPARE(history.at(2).subject, QStringLiteral("first"));
        QCOMPARE(history.at(2).path, QStringLiteral("old.txt"));
        QVERIFY(history.at(0).time > 1600000000);

        // The diff of one of those commits holds just this file.
        const QByteArray diff = git(repo, fileCommitDiffArguments(history.at(0)));
        QVERIFY(diff.contains("-three"));
        QVERIFY(diff.contains("+THREE"));
        QVERIFY(!diff.contains("other.txt"));
        QVERIFY(git(repo, fileCommitDiffArguments(history.at(1))).contains("rename from old.txt"));

        // Blame: line 3 is Maria's, the others still Alex's first commit.
        Blame blame = parseBlame(git(repo, blameArguments(QStringLiteral("new name.txt"))));
        QCOMPARE(blame.lines.size(), 8);
        QCOMPARE(blame.lines.at(2).text, QStringLiteral("THREE"));
        QCOMPARE(blame.lines.at(2).commitId, history.at(0).id);
        QCOMPARE(blame.lines.at(0).text, QStringLiteral("one"));
        QCOMPARE(blame.lines.at(0).commitId, history.at(2).id);
        const BlameCommit newest = blame.commits.value(history.at(0).id);
        QCOMPARE(newest.author, QStringLiteral("Maria"));
        QCOMPARE(newest.subject, QStringLiteral("change three"));
        QCOMPARE(newest.path, QStringLiteral("new name.txt"));
        QCOMPARE(newest.previousId, history.at(1).id);
        QCOMPARE(blame.commits.value(history.at(2).id).path, QStringLiteral("old.txt"));
        QVERIFY(blame.commits.value(history.at(2).id).previousId.isEmpty());

        // "Blame before this commit": the file as it was before Maria's change.
        blame = parseBlame(git(repo, blameArguments(newest.previousPath, newest.previousId)));
        QCOMPARE(blame.lines.at(2).text, QStringLiteral("three"));
        QCOMPARE(blame.lines.at(2).commitId, history.at(2).id);

        // A line edited on disk but not committed has the all-zero id.
        changed[5] = "SIX";
        writeFile(repo + QStringLiteral("/new name.txt"), text(changed));
        blame = parseBlame(git(repo, blameArguments(QStringLiteral("new name.txt"))));
        QVERIFY(isUncommitted(blame.lines.at(5).commitId));
        QVERIFY(!isUncommitted(blame.lines.at(4).commitId));
    }
};

QTEST_GUILESS_MAIN(FileHistoryTest)
#include "tst_filehistory.moc"
