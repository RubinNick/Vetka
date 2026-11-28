#include "core/GitExecutable.h"
#include "core/RepoQueue.h"
#include "core/StatusParser.h"

#include <QtTest>

using namespace vetka;

// Runs real git against a temporary repository.
class RepoQueueTest : public QObject {
    Q_OBJECT

    GitContext m_context;
    QTemporaryDir m_dir;

    GitCommand command(const QStringList &args, bool write = false) const
    {
        GitCommand c;
        c.args = args;
        c.workDir = m_dir.path();
        c.write = write;
        return c;
    }

    // Waits for one operation and returns its result.
    static GitResult wait(GitOperation *operation)
    {
        GitResult result;
        bool done = false;
        QObject::connect(operation, &GitOperation::finished, operation, [&](const GitResult &r) {
            result = r;
            done = true;
        });
        [&] { QTRY_VERIFY_WITH_TIMEOUT(done, 20000); }();
        return result;
    }

private slots:
    void initTestCase()
    {
        const auto git = GitExecutable::locate();
        QVERIFY2(git.has_value(), "git must be installed to run these tests");
        m_context.gitPath = git->path;
        QVERIFY(m_dir.isValid());

        RepoQueue queue(m_context);
        QVERIFY(wait(queue.run(command({"init", "-b", "main"}, true))).ok());
    }

    void readsStatusOfNewRepository()
    {
        QFile file(m_dir.filePath("hello.txt"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("hello\n");
        file.close();

        RepoQueue queue(m_context);
        const GitResult result = wait(queue.run(command(statusArguments())));
        QVERIFY2(result.ok(), result.err.constData());

        const StatusSummary status = parseStatus(result.out);
        QCOMPARE(status.branch, QStringLiteral("main"));
        QCOMPARE(status.untracked, 1);
        QCOMPARE(status.staged, 0);
    }

    void writesRunInOrderAndAlone()
    {
        RepoQueue queue(m_context);
        QStringList order;
        int running = 0;
        int maxRunning = 0;
        int finished = 0;

        const QStringList keys = {"vetka.a", "vetka.b", "vetka.c"};
        for (const QString &key : keys) {
            GitOperation *op = queue.run(command({"config", key, "1"}, true));
            connect(op, &GitOperation::finished, this, [&, key](const GitResult &r) {
                QVERIFY(r.ok());
                order << key;
                ++finished;
            });
        }
        // Sample how many commands run at once while the queue drains.
        QTimer sampler;
        connect(&sampler, &QTimer::timeout, this, [&] {
            running = queue.runningCount();
            maxRunning = qMax(maxRunning, running);
        });
        sampler.start(1);

        QTRY_COMPARE_WITH_TIMEOUT(finished, 3, 20000);
        QCOMPARE(order, keys);
        QVERIFY(maxRunning <= 1);
        QCOMPARE(queue.pendingCount(), 0);
        QCOMPARE(queue.runningCount(), 0);
    }

    void readsRunSideBySide()
    {
        RepoQueue queue(m_context);
        int finished = 0;
        for (int i = 0; i < 6; ++i) {
            GitOperation *op = queue.run(command({"rev-parse", "--git-dir"}));
            connect(op, &GitOperation::finished, this, [&](const GitResult &r) {
                QVERIFY(r.ok());
                ++finished;
            });
        }
        QTRY_COMPARE_WITH_TIMEOUT(finished, 6, 20000);
    }

    void cancelStopsRunningCommand()
    {
        RepoQueue queue(m_context);
        // A git alias that sleeps stands in for a slow network operation.
        GitOperation *op = queue.run(command({"-c", "alias.wait=!sleep 30", "wait"}));
        QTRY_VERIFY_WITH_TIMEOUT(op->isRunning(), 5000);
        QTest::qWait(200);

        QElapsedTimer timer;
        timer.start();
        op->cancel();
        const GitResult result = wait(op);
        QVERIFY(result.cancelled);
        QVERIFY(!result.ok());
        QVERIFY(timer.elapsed() < 10000);
    }

    void cancelBeforeStart()
    {
        RepoQueue queue(m_context);
        GitOperation *op = queue.run(command({"status"}));
        op->cancel();
        const GitResult result = wait(op);
        QVERIFY(result.cancelled);
        QCOMPARE(queue.runningCount(), 0);
    }

    void reportsMissingGit()
    {
        GitContext broken = m_context;
        broken.gitPath = m_dir.filePath("no-such-git");
        RepoQueue queue(broken);
        const GitResult result = wait(queue.run(command({"status"})));
        QVERIFY(result.startFailed);
        QVERIFY(!result.ok());
    }

    void reportsGitErrors()
    {
        RepoQueue queue(m_context);
        const GitResult result = wait(queue.run(command({"checkout", "no-such-branch"}, true)));
        QVERIFY(!result.ok());
        QVERIFY(result.exitCode != 0);
        QVERIFY(!result.err.isEmpty());
    }
};

QTEST_GUILESS_MAIN(RepoQueueTest)
#include "tst_repoqueue.moc"
