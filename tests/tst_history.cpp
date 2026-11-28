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
