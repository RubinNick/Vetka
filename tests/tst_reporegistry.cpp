#include "core/RepoRegistry.h"
#include "core/RepoScanner.h"

#include <QSignalSpy>
#include <QtTest>

using namespace vetka;

class RepoRegistryTest : public QObject {
    Q_OBJECT
private slots:
    void startsEmptyWithoutFile()
    {
        QTemporaryDir dir;
        RepoRegistry registry(dir.filePath("repositories.json"));
        QVERIFY(registry.paths().isEmpty());
    }

    void addsRemovesAndSignals()
    {
        QTemporaryDir dir;
        RepoRegistry registry(dir.filePath("repositories.json"));
        QSignalSpy changed(&registry, &RepoRegistry::changed);

        QVERIFY(registry.add("/work/alpha"));
        QVERIFY(!registry.add("/work/alpha"));  // already there
        QVERIFY(!registry.add("/work/alpha/")); // same folder, different spelling
        QVERIFY(!registry.add("/work/beta/../alpha"));
        QVERIFY(registry.add("/work/beta"));
        QCOMPARE(registry.paths(), QStringList({"/work/alpha", "/work/beta"}));
        QCOMPARE(changed.count(), 2);

        QVERIFY(registry.remove("/work/alpha/"));
        QVERIFY(!registry.remove("/work/alpha"));
        QVERIFY(!registry.contains("/work/alpha"));
        QVERIFY(registry.contains("/work/beta"));
        QCOMPARE(changed.count(), 3);
    }

    void survivesRestart()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath("nested/folder/repositories.json");
        {
            RepoRegistry registry(file);
            QCOMPARE(registry.addAll({"/work/one", "/work/two", "/work/one"}), 2);
        }
        RepoRegistry reloaded(file);
        QCOMPARE(reloaded.paths(), QStringList({"/work/one", "/work/two"}));
    }

    void normalizesSpelling()
    {
#ifdef Q_OS_WIN
        // Backslashes separate folders only on Windows; elsewhere they are ordinary characters.
        QCOMPARE(RepoRegistry::normalize("D:\\Work\\Vetka\\"), QStringLiteral("D:/Work/Vetka"));
        QCOMPARE(RepoRegistry::normalize("D:\\"), QStringLiteral("D:/"));
#endif
        QCOMPARE(RepoRegistry::normalize("/work//repo/./"), QStringLiteral("/work/repo"));
    }

    void ignoresBrokenFile()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath("repositories.json");
        QFile broken(file);
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("this is not json");
        broken.close();

        RepoRegistry registry(file);
        QVERIFY(registry.paths().isEmpty());
        QVERIFY(registry.add("/work/alpha")); // and it can still save
    }

    void scannerFindsRepositories()
    {
        QTemporaryDir dir;
        const QDir root(dir.path());
        // Two repositories, one nested inside the other's sibling folder, plus noise.
        QVERIFY(root.mkpath("alpha/.git"));
        QVERIFY(root.mkpath("group/beta/.git"));
        QVERIFY(root.mkpath("alpha/vendor/inner/.git")); // inside a repository: not listed
        QVERIFY(root.mkpath("plain/folder"));
        QVERIFY(root.mkpath(".hidden/gamma/.git"));
        QVERIFY(root.mkpath("node_modules/delta/.git"));
        QVERIFY(root.mkpath("a/b/c/d/e/deep/.git")); // deeper than the limit

        // A worktree or submodule has a ".git" file instead of a folder.
        QVERIFY(root.mkpath("worktree"));
        QFile gitFile(root.filePath("worktree/.git"));
        QVERIFY(gitFile.open(QIODevice::WriteOnly));
        gitFile.write("gitdir: ../alpha/.git/worktrees/worktree\n");
        gitFile.close();

        QStringList found = RepoScanner::scan(dir.path(), 4);
        found.sort();
        QCOMPARE(found, QStringList({root.filePath("alpha"), root.filePath("group/beta"),
                                     root.filePath("worktree")}));

        QCOMPARE(RepoScanner::scan(root.filePath("alpha")), QStringList({root.filePath("alpha")}));
        QVERIFY(RepoScanner::scan(root.filePath("plain")).isEmpty());
    }
};

QTEST_GUILESS_MAIN(RepoRegistryTest)
#include "tst_reporegistry.moc"
