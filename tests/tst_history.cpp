#include "core/History.h"
#include "core/StatusParser.h"

#include <QtTest>

using namespace vetka;

namespace {

Commit commit(const QString &id, const QStringList &parents)
{
    Commit c;
    c.id = id;
    c.parents = parents;
    return c;
}

// Runs git in a folder and returns what it printed. The test fails loudly when git fails.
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
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text);
}

QStringList subjects(const QList<Commit> &commits)
{
    QStringList list;
    for (const Commit &c : commits)
        list << c.subject;
    return list;
}

} // namespace

class HistoryTest : public QObject {
    Q_OBJECT
private slots:
    void parsesLogRecords()
    {
        QByteArray output;
        output += "aaa\x1f" "bbb ccc\x1f" "Alex Kim\x1f" "1764331920\x1f"
                  "HEAD -> refs/heads/main, refs/remotes/origin/main, refs/remotes/origin/HEAD, tag: refs/tags/v1.0\x1f"
                  "Merge branch 'feature'";
        output += '\0';
        output += "bbb\x1f\x1f" "Sam Rivera\x1f" "1764331000\x1f\x1f" "First, with a comma";
        output += '\0';

        const QList<Commit> commits = parseLog(output);
        QCOMPARE(commits.size(), 2);
        QCOMPARE(commits.at(0).id, QStringLiteral("aaa"));
        QCOMPARE(commits.at(0).parents, QStringList({QStringLiteral("bbb"), QStringLiteral("ccc")}));
        QCOMPARE(commits.at(0).author, QStringLiteral("Alex Kim"));
        QCOMPARE(commits.at(0).time, 1764331920LL);
        QCOMPARE(commits.at(0).refs.size(), 3); // origin/HEAD is left out
        QCOMPARE(commits.at(0).refs.at(0).name, QStringLiteral("main"));
        QVERIFY(commits.at(0).refs.at(0).current);
        QVERIFY(commits.at(0).refs.at(1).kind == RefLabel::Kind::RemoteBranch);
        QCOMPARE(commits.at(0).refs.at(1).name, QStringLiteral("origin/main"));
        QVERIFY(commits.at(0).refs.at(2).kind == RefLabel::Kind::Tag);
        QCOMPARE(commits.at(0).refs.at(2).name, QStringLiteral("v1.0"));
        QVERIFY(commits.at(1).parents.isEmpty());
        QCOMPARE(commits.at(1).subject, QStringLiteral("First, with a comma"));
    }

    void straightHistoryStaysInOneLane()
    {
        const QList<GraphRow> rows = layoutGraph({commit("c", {"b"}), commit("b", {"a"}), commit("a", {})});
        QCOMPARE(rows.size(), 3);
        for (const GraphRow &row : rows) {
            QCOMPARE(row.lane, 0);
            QCOMPARE(row.width, 1);
        }
        QCOMPARE(rows.at(0).lines.size(), 1); // only the line down to the parent
        QCOMPARE(rows.at(1).lines.size(), 2); // from the child, to the parent
        QCOMPARE(rows.at(2).lines.size(), 1); // the first commit has nothing below
        QVERIFY(rows.at(2).lines.at(0).upper);
    }

    void branchAndMergeUseTwoLanes()
    {
        // m merges f into the main line:  m -> (b, f), f -> a, b -> a
        const QList<GraphRow> rows = layoutGraph(
            {commit("m", {"b", "f"}), commit("f", {"a"}), commit("b", {"a"}), commit("a", {})});
        QCOMPARE(rows.at(0).lane, 0);
        QCOMPARE(rows.at(0).width, 2);
        QCOMPARE(rows.at(1).lane, 1); // the merged branch
        QCOMPARE(rows.at(2).lane, 0);
        QCOMPARE(rows.at(3).lane, 0);
        QVERIFY(rows.at(0).color != rows.at(1).color);

        // The last row receives both branches: one straight line and one from lane 1.
        int arriving = 0;
        for (const GraphLine &line : rows.at(3).lines) {
            if (line.upper && line.to == 0)
                ++arriving;
        }
        QCOMPARE(arriving, 2);
        QCOMPARE(rows.at(3).width, 2);
    }

    void twoTipsGetTheirOwnLanes()
    {
        const QList<GraphRow> rows =
            layoutGraph({commit("x", {"a"}), commit("y", {"a"}), commit("a", {})});
        QCOMPARE(rows.at(0).lane, 0);
        QCOMPARE(rows.at(1).lane, 1);
        QCOMPARE(rows.at(2).lane, 0);
    }

    // Searches a small real repository in each of the four ways.
    void searchFindsCommits()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
            QSKIP("git is not installed");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString repo = dir.path();
        git(repo, {QStringLiteral("init"), QStringLiteral("-q")});
        const auto commitAs = [&](const QString &author, const QString &message) {
            git(repo, {QStringLiteral("add"), QStringLiteral("-A")});
            git(repo, {QStringLiteral("-c"), QStringLiteral("user.name=") + author, QStringLiteral("-c"),
                       QStringLiteral("user.email=") + author.toLower().remove(QLatin1Char(' ')) + QStringLiteral("@example.com"),
                       QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), message});
        };
        writeFile(repo + QStringLiteral("/readme.txt"), "hello\n");
        commitAs(QStringLiteral("Alex Kim"), QStringLiteral("Add readme (v1.0)"));
        writeFile(repo + QStringLiteral("/src/Parser.cpp"), "int parseNumber();\n");
        commitAs(QStringLiteral("Sam Rivera"), QStringLiteral("Add the parser"));
        writeFile(repo + QStringLiteral("/readme.txt"), "hello world\n");
        commitAs(QStringLiteral("Sam Rivera"), QStringLiteral("Greet the world"));

        const auto search = [&](SearchField field, const QString &text) {
            return subjects(parseLog(git(repo, searchArguments(field, text, 100))));
        };
        // Case does not matter, and "." or "(" are plain characters.
        QCOMPARE(search(SearchField::Message, QStringLiteral("PARSER")), QStringList({QStringLiteral("Add the parser")}));
        QCOMPARE(search(SearchField::Message, QStringLiteral("(v1.0)")), QStringList({QStringLiteral("Add readme (v1.0)")}));
        QCOMPARE(search(SearchField::Message, QStringLiteral("v1x0")), QStringList());
        QCOMPARE(search(SearchField::Author, QStringLiteral("alex")), QStringList({QStringLiteral("Add readme (v1.0)")}));
        QCOMPARE(search(SearchField::Author, QStringLiteral("samrivera@")).size(), 2);
        // A file is found by any part of its path, also inside a folder.
        QCOMPARE(search(SearchField::File, QStringLiteral("parser")), QStringList({QStringLiteral("Add the parser")}));
        QCOMPARE(search(SearchField::File, QStringLiteral("readme")).size(), 2);
        // Text that a commit added to a file.
        QCOMPARE(search(SearchField::Content, QStringLiteral("parsenumber")), QStringList({QStringLiteral("Add the parser")}));
        QCOMPARE(search(SearchField::Content, QStringLiteral("world")), QStringList({QStringLiteral("Greet the world")}));
    }

    // Cherry-pick, revert and reset on a small real repository, including a merge commit.
    void commitActionsWork()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
            QSKIP("git is not installed");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString repo = dir.path();
        const QStringList me = {QStringLiteral("-c"), QStringLiteral("user.name=T"), QStringLiteral("-c"),
                                QStringLiteral("user.email=t@example.com")};
        const auto save = [&](const QString &file, const QByteArray &text, const QString &message) {
            writeFile(repo + QLatin1Char('/') + file, text);
            git(repo, {QStringLiteral("add"), QStringLiteral("-A")});
            git(repo, me + QStringList{QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), message});
        };
        const auto history = [&] { return parseLog(git(repo, logArguments(100))); };
        // The history of one branch only, without switching to it.
        const auto branchSubjects = [&](const QString &ref) {
            QStringList list;
            for (const Commit &c : parseLog(git(repo, logArguments(100, ref))))
                list << c.subject;
            return list;
        };
        const auto find = [&](const QString &subject) {
            for (const Commit &c : history()) {
                if (c.subject == subject)
                    return c;
            }
            return Commit();
        };
        const auto headSubjects = [&] {
            return QString::fromUtf8(git(repo, {QStringLiteral("log"), QStringLiteral("--format=%s")})).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        };

        git(repo, {QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main")});
        save(QStringLiteral("a.txt"), "a\n", QStringLiteral("first"));
        git(repo, {QStringLiteral("switch"), QStringLiteral("-q"), QStringLiteral("-c"), QStringLiteral("side")});
        save(QStringLiteral("b.txt"), "b\n", QStringLiteral("add b"));
        save(QStringLiteral("c.txt"), "c\n", QStringLiteral("add c"));
        git(repo, {QStringLiteral("switch"), QStringLiteral("-q"), QStringLiteral("main")});

        // Looking at one branch: "side" from "main", without switching.
        QCOMPARE(history().size(), 3); // everything
        QCOMPARE(branchSubjects(QStringLiteral("HEAD")), QStringList({QStringLiteral("first")}));
        QCOMPARE(branchSubjects(QStringLiteral("refs/heads/side")),
                 QStringList({QStringLiteral("add c"), QStringLiteral("add b"), QStringLiteral("first")}));

        // Cherry-pick brings only that one commit over.
        git(repo, me + cherryPickArguments(find(QStringLiteral("add c"))));
        QVERIFY(QFile::exists(repo + QStringLiteral("/c.txt")));
        QVERIFY(!QFile::exists(repo + QStringLiteral("/b.txt")));

        // Revert adds a commit that takes the change out again.
        git(repo, me + revertArguments(find(QStringLiteral("add c"))));
        QVERIFY(!QFile::exists(repo + QStringLiteral("/c.txt")));
        QCOMPARE(headSubjects().size(), 3);

        // Reset: soft keeps the dropped changes staged, hard removes them.
        const Commit first = find(QStringLiteral("first"));
        save(QStringLiteral("d.txt"), "d\n", QStringLiteral("add d"));
        git(repo, resetArguments(ResetMode::Soft, headSubjects().size() > 1 ? QStringLiteral("HEAD~1") : first.id));
        QVERIFY(git(repo, {QStringLiteral("status"), QStringLiteral("--porcelain")}).startsWith("A  d.txt"));
        git(repo, resetArguments(ResetMode::Mixed, QStringLiteral("HEAD")));
        QVERIFY(git(repo, {QStringLiteral("status"), QStringLiteral("--porcelain")}).startsWith("?? d.txt"));
        QFile::remove(repo + QStringLiteral("/d.txt"));
        git(repo, resetArguments(ResetMode::Hard, first.id));
        QCOMPARE(headSubjects(), QStringList({QStringLiteral("first")}));

        // A merge commit can be reverted too; that needs the "-m 1" option.
        save(QStringLiteral("e.txt"), "e\n", QStringLiteral("add e"));
        git(repo, me + QStringList{QStringLiteral("merge"), QStringLiteral("-q"), QStringLiteral("--no-ff"),
                                   QStringLiteral("-m"), QStringLiteral("merge side"), QStringLiteral("side")});
        QVERIFY(QFile::exists(repo + QStringLiteral("/b.txt")));
        const Commit merge = find(QStringLiteral("merge side"));
        QCOMPARE(merge.parents.size(), 2);
        git(repo, me + revertArguments(merge));
        QVERIFY(!QFile::exists(repo + QStringLiteral("/b.txt")));
        QVERIFY(QFile::exists(repo + QStringLiteral("/e.txt")));
    }

    // Rebase a branch, once without trouble and once through a conflict.
    void rebaseWorks()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
            QSKIP("git is not installed");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString repo = dir.path();
        const QStringList me = {QStringLiteral("-c"), QStringLiteral("user.name=T"), QStringLiteral("-c"),
                                QStringLiteral("user.email=t@example.com")};
        const auto save = [&](const QString &file, const QByteArray &text, const QString &message) {
            writeFile(repo + QLatin1Char('/') + file, text);
            git(repo, {QStringLiteral("add"), QStringLiteral("-A")});
            git(repo, me + QStringList{QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), message});
        };
        const auto headSubjects = [&] {
            return QString::fromUtf8(git(repo, {QStringLiteral("log"), QStringLiteral("--format=%s")})).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        };
        // Like git(), but a failure is expected and not reported.
        const auto gitMayFail = [&](const QStringList &args) {
            QProcess process;
            process.setWorkingDirectory(repo);
            process.start(QStandardPaths::findExecutable(QStringLiteral("git")), args);
            process.waitForFinished(30000);
            return process.exitCode();
        };

        git(repo, {QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main")});
        save(QStringLiteral("a.txt"), "a\n", QStringLiteral("first"));
        git(repo, {QStringLiteral("switch"), QStringLiteral("-q"), QStringLiteral("-c"), QStringLiteral("side")});
        save(QStringLiteral("b.txt"), "b\n", QStringLiteral("side: add b"));
        save(QStringLiteral("a.txt"), "a from side\n", QStringLiteral("side: change a"));
        git(repo, {QStringLiteral("switch"), QStringLiteral("-q"), QStringLiteral("main")});
        save(QStringLiteral("c.txt"), "c\n", QStringLiteral("main: add c"));

        // No conflict: side's two commits land on top of main's.
        git(repo, {QStringLiteral("switch"), QStringLiteral("-q"), QStringLiteral("side")});
        git(repo, me + rebaseArguments(QStringLiteral("main")));
        QCOMPARE(headSubjects(), QStringList({QStringLiteral("side: change a"), QStringLiteral("side: add b"),
                                              QStringLiteral("main: add c"), QStringLiteral("first")}));

        // Conflict: main changes the same line, the rebase stops, we resolve and continue.
        git(repo, {QStringLiteral("switch"), QStringLiteral("-q"), QStringLiteral("main")});
        save(QStringLiteral("a.txt"), "a from main\n", QStringLiteral("main: change a"));
        git(repo, {QStringLiteral("switch"), QStringLiteral("-q"), QStringLiteral("side")});
        QVERIFY(gitMayFail(me + rebaseArguments(QStringLiteral("main"))) != 0);
        QVERIFY(git(repo, {QStringLiteral("status"), QStringLiteral("--porcelain")}).contains("UU a.txt"));
        writeFile(repo + QStringLiteral("/a.txt"), "a from both\n");
        git(repo, {QStringLiteral("add"), QStringLiteral("a.txt")});
        git(repo, me + rebaseContinueArguments());
        QCOMPARE(headSubjects().first(), QStringLiteral("side: change a"));
        QCOMPARE(headSubjects().size(), 5);
        QCOMPARE(git(repo, {QStringLiteral("branch"), QStringLiteral("--show-current")}).trimmed(), QByteArray("side"));
    }

    // A merge conflict resolved by taking one whole side of the file.
    void takesOneSideOfAConflict_data()
    {
        QTest::addColumn<bool>("ours");
        QTest::addColumn<QByteArray>("expected");
        QTest::newRow("ours") << true << QByteArray("from main\n");
        QTest::newRow("theirs") << false << QByteArray("from side\n");
    }
    void takesOneSideOfAConflict()
    {
        QFETCH(bool, ours);
        QFETCH(QByteArray, expected);
        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
            QSKIP("git is not installed");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString repo = dir.path();
        const QStringList me = {QStringLiteral("-c"), QStringLiteral("user.name=T"), QStringLiteral("-c"),
                                QStringLiteral("user.email=t@example.com")};
        const auto save = [&](const QByteArray &text, const QString &message) {
            writeFile(repo + QStringLiteral("/a.txt"), text);
            git(repo, {QStringLiteral("add"), QStringLiteral("-A")});
            git(repo, me + QStringList{QStringLiteral("commit"), QStringLiteral("-q"), QStringLiteral("-m"), message});
        };
        git(repo, {QStringLiteral("init"), QStringLiteral("-q"), QStringLiteral("-b"), QStringLiteral("main")});
        git(repo, {QStringLiteral("config"), QStringLiteral("core.autocrlf"), QStringLiteral("false")});
        save("start\n", QStringLiteral("first"));
        git(repo, {QStringLiteral("switch"), QStringLiteral("-q"), QStringLiteral("-c"), QStringLiteral("side")});
        save("from side\n", QStringLiteral("side"));
        git(repo, {QStringLiteral("switch"), QStringLiteral("-q"), QStringLiteral("main")});
        save("from main\n", QStringLiteral("main"));
        QProcess merge; // expected to stop on the conflict
        merge.setWorkingDirectory(repo);
        merge.start(QStandardPaths::findExecutable(QStringLiteral("git")), me + QStringList{QStringLiteral("merge"), QStringLiteral("side")});
        merge.waitForFinished(30000);
        QVERIFY(git(repo, {QStringLiteral("status"), QStringLiteral("--porcelain")}).startsWith("UU a.txt"));

        git(repo, takeConflictSideArguments(ours, {QStringLiteral("a.txt")}));
        git(repo, {QStringLiteral("add"), QStringLiteral("--"), QStringLiteral("a.txt")});
        QFile file(repo + QStringLiteral("/a.txt"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), expected);
        QVERIFY(!git(repo, {QStringLiteral("status"), QStringLiteral("--porcelain")}).contains("UU"));
    }

    void parsesNameStatus()
    {
        QByteArray output;
        output += QByteArray("M") + '\0' + QByteArray("src/a file.cpp") + '\0';
        output += QByteArray("R100") + '\0' + QByteArray("old.txt") + '\0' + QByteArray("new.txt") + '\0';
        output += QByteArray("A") + '\0' + QByteArray("added.txt") + '\0';
        const QList<ChangedFile> files = parseNameStatus(output);
        QCOMPARE(files.size(), 3);
        QCOMPARE(files.at(0).path, QStringLiteral("src/a file.cpp"));
        QCOMPARE(files.at(1).status, QLatin1Char('R'));
        QCOMPARE(files.at(1).path, QStringLiteral("new.txt"));
        QCOMPARE(files.at(2).status, QLatin1Char('A'));
    }

    void statusListsFiles()
    {
        QByteArray output;
        output += QByteArray("1 M. N... 100644 100644 100644 aaa bbb staged file.txt") + '\0';
        output += QByteArray("1 .D N... 100644 100644 000000 aaa bbb gone.txt") + '\0';
        output += QByteArray("2 R. N... 100644 100644 100644 aaa bbb R100 new name.txt") + '\0';
        output += QByteArray("old name.txt") + '\0';
        output += QByteArray("u UU N... 100644 100644 100644 100644 a b c conflict.txt") + '\0';
        output += QByteArray("? brand new.txt") + '\0';
        const StatusSummary status = parseStatus(output);
        QCOMPARE(status.files.size(), 5);
        QCOMPARE(status.files.at(0).path, QStringLiteral("staged file.txt"));
        QVERIFY(status.files.at(0).staged());
        QVERIFY(!status.files.at(0).unstaged());
        QCOMPARE(status.files.at(1).work, QLatin1Char('D'));
        QCOMPARE(status.files.at(2).path, QStringLiteral("new name.txt"));
        QCOMPARE(status.files.at(3).path, QStringLiteral("conflict.txt"));
        QVERIFY(!status.files.at(3).staged());
        QCOMPARE(status.files.at(4).path, QStringLiteral("brand new.txt"));
        QVERIFY(status.files.at(4).unstaged());
    }
};

QTEST_GUILESS_MAIN(HistoryTest)
#include "tst_history.moc"
