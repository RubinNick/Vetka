#include "core/GitExecutable.h"
#include "core/StatusParser.h"

#include <QtTest>

using namespace vetka;

class StatusParserTest : public QObject {
    Q_OBJECT
private slots:
    void parsesBranchHeaders()
    {
        QByteArray output;
        output += QByteArray("# branch.oid 1234567890abcdef") + '\0';
        output += QByteArray("# branch.head feature/login") + '\0';
        output += QByteArray("# branch.upstream origin/feature/login") + '\0';
        output += QByteArray("# branch.ab +2 -3") + '\0';
        const StatusSummary status = parseStatus(output);
        QCOMPARE(status.branch, QStringLiteral("feature/login"));
        QCOMPARE(status.upstream, QStringLiteral("origin/feature/login"));
        QCOMPARE(status.headCommit, QStringLiteral("1234567890abcdef"));
        QCOMPARE(status.ahead, 2);
        QCOMPARE(status.behind, 3);
        QCOMPARE(status.pending(), 0);
    }

    void countsEntries()
    {
        QByteArray output;
        output += QByteArray("# branch.head main") + '\0';
        output += QByteArray("1 M. N... 100644 100644 100644 aaa bbb staged.txt") + '\0';
        output += QByteArray("1 .M N... 100644 100644 100644 aaa bbb unstaged.txt") + '\0';
        output += QByteArray("1 MM N... 100644 100644 100644 aaa bbb both.txt") + '\0';
        output += QByteArray("2 R. N... 100644 100644 100644 aaa bbb R100 new.txt") + '\0';
        output += QByteArray("1 this is the old name of the rename.txt") + '\0'; // must be skipped
        output += QByteArray("u UU N... 100644 100644 100644 100644 a b c conflict.txt") + '\0';
        output += QByteArray("? untracked one.txt") + '\0';
        output += QByteArray("? untracked two.txt") + '\0';

        const StatusSummary status = parseStatus(output);
        QCOMPARE(status.staged, 3);
        QCOMPARE(status.unstaged, 2);
        QCOMPARE(status.conflicted, 1);
        QCOMPARE(status.untracked, 2);
        QCOMPARE(status.pending(), 8);
    }

    void detachedHead()
    {
        const QByteArray output = QByteArray("# branch.oid abc") + '\0' + QByteArray("# branch.head (detached)") + '\0';
        const StatusSummary status = parseStatus(output);
        QVERIFY(status.detached());
        QCOMPARE(status.headCommit, QStringLiteral("abc"));
    }

    void parsesGitVersions()
    {
        QCOMPARE(GitExecutable::parseVersion(QStringLiteral("git version 2.43.0")), QVersionNumber(2, 43, 0));
        QCOMPARE(GitExecutable::parseVersion(QStringLiteral("git version 2.47.1.windows.2")),
                 QVersionNumber(2, 47, 1));
        QCOMPARE(GitExecutable::parseVersion(QStringLiteral("git version 2.39.5 (Apple Git-154)")),
                 QVersionNumber(2, 39, 5));
        QVERIFY(GitExecutable::parseVersion(QStringLiteral("nonsense")).isNull());
    }
};

QTEST_GUILESS_MAIN(StatusParserTest)
#include "tst_statusparser.moc"
