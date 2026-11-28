#include "core/Patch.h"

#include <QtTest>

using namespace vetka;

namespace {

QByteArray git(const QString &folder, const QStringList &args, const QByteArray &input = {})
{
    QProcess process;
    process.setWorkingDirectory(folder);
    process.start(QStandardPaths::findExecutable(QStringLiteral("git")), args);
    process.write(input);
    process.closeWriteChannel();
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

// Thirty numbered lines; the listed ones get "changed" added.
QByteArray numberedLines(const QList<int> &changed, const QByteArray &lineEnd = "\n")
{
    QByteArray text;
    for (int i = 1; i <= 30; ++i)
        text += "line " + QByteArray::number(i) + (changed.contains(i) ? " changed" : "") + lineEnd;
    return text;
}

} // namespace

class PatchTest : public QObject {
    Q_OBJECT
private slots:
    void cutsOutOneBlock()
    {
        const QByteArray diff = "diff --git a/f.txt b/f.txt\nindex 111..222 100644\n--- a/f.txt\n+++ b/f.txt\n"
                                "@@ -1,2 +1,2 @@\n-one\n+ONE\n two\n"
                                "@@ -10,2 +10,3 @@ void f()\n ten\n+new\n eleven\n";
        QCOMPARE(hunkCount(diff), 2);
        QCOMPARE(hunkPatch(diff, 1),
                 QByteArray("diff --git a/f.txt b/f.txt\nindex 111..222 100644\n--- a/f.txt\n+++ b/f.txt\n"
                            "@@ -10,2 +10,3 @@ void f()\n ten\n+new\n eleven\n"));
        QVERIFY(hunkPatch(diff, 0).endsWith("+ONE\n two\n"));
        QVERIFY(hunkPatch(diff, 2).isEmpty());
        QVERIFY(hunkPatch(diff, -1).isEmpty());
    }

    void binaryAndEmptyHaveNoBlocks()
    {
        QCOMPARE(hunkCount(QByteArray()), 0);
        QCOMPARE(hunkCount("diff --git a/a.png b/a.png\nBinary files a/a.png and b/a.png differ\n"), 0);
        // A conflicted file is printed with "@@@" headers, which are not single blocks.
        QCOMPARE(hunkCount("diff --cc f.txt\n@@@ -1,1 -1,1 +1,5 @@@\n"), 0);
    }

    // The real thing: stage, unstage and discard single blocks with git itself.
    void gitAcceptsTheBlocks_data()
    {
        QTest::addColumn<QByteArray>("lineEnd");
        QTest::newRow("unix line ends") << QByteArray("\n");
        QTest::newRow("windows line ends") << QByteArray("\r\n");
    }
    void gitAcceptsTheBlocks()
    {
        QFETCH(QByteArray, lineEnd);
        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty())
            QSKIP("git is not installed");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString repo = dir.path();
        const QString file = repo + QStringLiteral("/f.txt");
        git(repo, {QStringLiteral("init"), QStringLiteral("-q")});
        git(repo, {QStringLiteral("config"), QStringLiteral("core.autocrlf"), QStringLiteral("false")});
        writeFile(file, numberedLines({}, lineEnd));
        git(repo, {QStringLiteral("add"), QStringLiteral("-A")});
        git(repo, {QStringLiteral("-c"), QStringLiteral("user.name=T"), QStringLiteral("-c"),
                   QStringLiteral("user.email=t@example.com"), QStringLiteral("commit"), QStringLiteral("-q"),
                   QStringLiteral("-m"), QStringLiteral("first")});
        // Two changes far apart give two blocks.
        writeFile(file, numberedLines({3, 25}, lineEnd));
        const QStringList diffArgs = {QStringLiteral("diff"), QStringLiteral("--"), QStringLiteral("f.txt")};
        const QStringList cachedArgs = {QStringLiteral("diff"), QStringLiteral("--cached"), QStringLiteral("--"),
                                        QStringLiteral("f.txt")};
        const QByteArray diff = git(repo, diffArgs);
        QCOMPARE(hunkCount(diff), 2);

        // Stage the second block only.
        git(repo, {QStringLiteral("apply"), QStringLiteral("--cached"), QStringLiteral("--whitespace=nowarn"),
                   QStringLiteral("-")}, hunkPatch(diff, 1));
        QByteArray staged = git(repo, cachedArgs);
        QCOMPARE(hunkCount(staged), 1);
        QVERIFY(staged.contains("+line 25 changed"));
        QVERIFY(!staged.contains("line 3 changed"));
        QCOMPARE(hunkCount(git(repo, diffArgs)), 1); // the first block is still unstaged

        // Unstage it again.
        git(repo, {QStringLiteral("apply"), QStringLiteral("--cached"), QStringLiteral("--reverse"),
                   QStringLiteral("--whitespace=nowarn"), QStringLiteral("-")}, hunkPatch(staged, 0));
        QCOMPARE(hunkCount(git(repo, cachedArgs)), 0);
        QCOMPARE(hunkCount(git(repo, diffArgs)), 2);

        // Discard the first block: the file on disk loses that change and keeps the other.
        git(repo, {QStringLiteral("apply"), QStringLiteral("--reverse"), QStringLiteral("--whitespace=nowarn"),
                   QStringLiteral("-")}, hunkPatch(git(repo, diffArgs), 0));
        QFile result(file);
        QVERIFY(result.open(QIODevice::ReadOnly));
        QCOMPARE(result.readAll(), numberedLines({25}, lineEnd));
    }
};

QTEST_GUILESS_MAIN(PatchTest)
#include "tst_patch.moc"
