#include "core/Conflict.h"

#include <QtTest>

using namespace vetka;

class ConflictTest : public QObject {
    Q_OBJECT
private slots:
    void findsBlocks()
    {
        const QString text = QStringLiteral("top\n<<<<<<< HEAD\nmine 1\nmine 2\n=======\ntheirs\n>>>>>>> side\nmiddle\n"
                                            "<<<<<<< HEAD\n=======\nadded by them\n>>>>>>> side\nend\n");
        const QList<ConflictBlock> blocks = findConflicts(text);
        QCOMPARE(blocks.size(), 2);
        QCOMPARE(blocks.at(0).ours, QStringLiteral("mine 1\nmine 2\n"));
        QCOMPARE(blocks.at(0).theirs, QStringLiteral("theirs\n"));
        QCOMPARE(text.mid(blocks.at(0).start, 12), QStringLiteral("<<<<<<< HEAD"));
        QCOMPARE(text.mid(blocks.at(0).end, 6), QStringLiteral("middle"));
        QCOMPARE(blocks.at(1).ours, QString());
        QCOMPARE(blocks.at(1).theirs, QStringLiteral("added by them\n"));
        QCOMPARE(text.mid(blocks.at(1).end), QStringLiteral("end\n"));
    }

    void skipsTheBasePartAndBrokenBlocks()
    {
        // "diff3" style has a third part between ||||||| and =======.
        const QList<ConflictBlock> diff3 = findConflicts(
            QStringLiteral("<<<<<<< HEAD\nmine\n||||||| base\nold\n=======\ntheirs\n>>>>>>> side\n"));
        QCOMPARE(diff3.size(), 1);
        QCOMPARE(diff3.at(0).ours, QStringLiteral("mine\n"));
        QCOMPARE(diff3.at(0).theirs, QStringLiteral("theirs\n"));
        // Not conflicts: a line of equal signs in normal text, an opened block that never closes.
        QCOMPARE(findConflicts(QStringLiteral("Title\n=======\ntext\n")).size(), 0);
        QCOMPARE(findConflicts(QStringLiteral("<<<<<<< HEAD\nmine\n=======\ntheirs\n")).size(), 0);
        // A block at the very end of a file without a final line break.
        const QString noBreak = QStringLiteral("<<<<<<< HEAD\nmine\n=======\ntheirs\n>>>>>>> side");
        const QList<ConflictBlock> last = findConflicts(noBreak);
        QCOMPARE(last.size(), 1);
        QCOMPARE(last.at(0).end, noBreak.size());
    }

    void appliesChoices()
    {
        const QString text = QStringLiteral("a\n<<<<<<< HEAD\nmine\n=======\ntheirs\n>>>>>>> side\nz\n");
        const ConflictBlock block = findConflicts(text).at(0);
        const auto apply = [&](ConflictChoice choice) {
            return text.left(block.start) + resolvedLines(block, choice) + text.mid(block.end);
        };
        QCOMPARE(apply(ConflictChoice::Ours), QStringLiteral("a\nmine\nz\n"));
        QCOMPARE(apply(ConflictChoice::Theirs), QStringLiteral("a\ntheirs\nz\n"));
        QCOMPARE(apply(ConflictChoice::Both), QStringLiteral("a\nmine\ntheirs\nz\n"));
    }

    void keepsLineEndsAndMark()
    {
        const QByteArray windows = "\xEF\xBB\xBF" "one\r\ntwo \xC3\xA9\r\n";
        const ConflictFile file = decodeConflictFile(windows);
        QVERIFY(file.readable);
        QVERIFY(file.windowsLineEnds);
        QVERIFY(file.byteOrderMark);
        QCOMPARE(file.text, QStringLiteral("one\ntwo é\n"));
        QCOMPARE(encodeConflictFile(file, file.text), windows);

        const ConflictFile unix = decodeConflictFile("one\ntwo\n");
        QVERIFY(unix.readable && !unix.windowsLineEnds && !unix.byteOrderMark);
        QCOMPARE(encodeConflictFile(unix, QStringLiteral("one\n")), QByteArray("one\n"));

        QVERIFY(!decodeConflictFile(QByteArray("a\0b", 3)).readable);   // binary
        QVERIFY(!decodeConflictFile("caf\xE9\n").readable);             // Latin-1, not UTF-8
        QVERIFY(!decodeConflictFile("one\r\ntwo\n").readable);          // mixed line ends
    }
};

QTEST_GUILESS_MAIN(ConflictTest)
#include "tst_conflict.moc"
