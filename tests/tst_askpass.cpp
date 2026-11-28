#include "core/AskpassBroker.h"
#include "core/AskpassProtocol.h"
#include "core/GitExecutable.h"
#include "core/RepoQueue.h"

#include <QProcess>
#include <QtTest>

using namespace vetka;

// Starts the real vetka-askpass helper and checks the round trip through the broker.
class AskpassTest : public QObject {
    Q_OBJECT

    // The broker lives in this thread, so wait with the event loop running.
    static bool waitForExit(QProcess &helper)
    {
        return QTest::qWaitFor([&] { return helper.state() == QProcess::NotRunning; }, 20000);
    }

    static void startHelper(QProcess &helper, const AskpassBroker &broker, const QString &prompt)
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(askpass::SocketEnvVar, broker.socketName());
        env.insert(askpass::ContextEnvVar, QStringLiteral("/work/demo"));
        helper.setProcessEnvironment(env);
        helper.start(QStringLiteral(VETKA_ASKPASS_PATH), {prompt});
    }

private slots:
    void classifiesPrompts()
    {
        using Kind = PromptRequest::Kind;
        QCOMPARE(AskpassBroker::classify("Enter passphrase for key '/home/me/.ssh/id_ed25519': "), Kind::Passphrase);
        QCOMPARE(AskpassBroker::classify("Password for 'https://me@github.com': "), Kind::Password);
        QCOMPARE(AskpassBroker::classify("Username for 'https://github.com': "), Kind::Username);
        QCOMPARE(AskpassBroker::classify("Are you sure you want to continue connecting (yes/no/[fingerprint])? "),
                 Kind::HostKeyConfirm);
        QCOMPARE(AskpassBroker::classify("Something else"), Kind::Other);
    }

    void answerReachesHelper()
    {
        AskpassBroker broker;
        QVERIFY(broker.start());

        PromptRequest seen;
        connect(&broker, &AskpassBroker::promptRequested, this, [&](const PromptRequest &request) {
            seen = request;
            broker.answer(request.id, QStringLiteral("s3cret pässword"));
        });

        QProcess helper;
        startHelper(helper, broker, QStringLiteral("Password for 'https://me@example.com': "));
        QVERIFY(waitForExit(helper));

        QCOMPARE(helper.exitCode(), 0);
        QCOMPARE(QString::fromUtf8(helper.readAllStandardOutput()).trimmed(), QStringLiteral("s3cret pässword"));
        QCOMPARE(seen.kind, PromptRequest::Kind::Password);
        QVERIFY(seen.secret());
        QCOMPARE(seen.context, QStringLiteral("/work/demo"));
    }

    void rejectionMakesHelperFail()
    {
        AskpassBroker broker;
        QVERIFY(broker.start());
        connect(&broker, &AskpassBroker::promptRequested, this,
                [&](const PromptRequest &request) { broker.reject(request.id); });

        QProcess helper;
        startHelper(helper, broker, QStringLiteral("Enter passphrase for key 'k': "));
        QVERIFY(waitForExit(helper));
        QVERIFY(helper.exitCode() != 0);
        QVERIFY(helper.readAllStandardOutput().isEmpty());
    }

    void killedHelperWithdrawsPrompt()
    {
        AskpassBroker broker;
        QVERIFY(broker.start());
        quint64 asked = 0;
        quint64 withdrawn = 0;
        connect(&broker, &AskpassBroker::promptRequested, this,
                [&](const PromptRequest &request) { asked = request.id; });
        connect(&broker, &AskpassBroker::promptWithdrawn, this, [&](quint64 id) { withdrawn = id; });

        QProcess helper;
        startHelper(helper, broker, QStringLiteral("Password: "));
        QTRY_VERIFY_WITH_TIMEOUT(asked != 0, 20000);
        helper.kill();
        QVERIFY(waitForExit(helper));
        QTRY_COMPARE_WITH_TIMEOUT(withdrawn, asked, 20000);
    }

    // The whole chain: queue -> git -> vetka-askpass -> broker -> answer -> git.
    void gitAsksThroughBroker()
    {
        const auto git = GitExecutable::locate();
        QVERIFY2(git.has_value(), "git must be installed to run these tests");

        AskpassBroker broker;
        QVERIFY(broker.start());
        QStringList prompts;
        connect(&broker, &AskpassBroker::promptRequested, this, [&](const PromptRequest &request) {
            prompts << request.text;
            if (request.kind == PromptRequest::Kind::Username)
                broker.answer(request.id, QStringLiteral("alice"));
            else
                broker.answer(request.id, QStringLiteral("t0ken"));
        });

        QTemporaryDir dir;
        GitContext context;
        context.gitPath = git->path;
        context.askpassPath = QStringLiteral(VETKA_ASKPASS_PATH);
        context.askpassSocket = broker.socketName();
        RepoQueue queue(context);

        // "git credential fill" asks for whatever is missing, exactly as a fetch over HTTPS would.
        GitCommand command;
        command.args = {"-c", "credential.helper=", "credential", "fill"};
        command.workDir = dir.path();
        command.stdinData = "protocol=https\nhost=example.com\n\n";

        GitResult result;
        bool done = false;
        queue.run(command, this, [&](const GitResult &r) {
            result = r;
            done = true;
        });
        QTRY_VERIFY_WITH_TIMEOUT(done, 30000);

        QVERIFY2(result.ok(), result.err.constData());
        QVERIFY(result.out.contains("username=alice"));
        QVERIFY(result.out.contains("password=t0ken"));
        QCOMPARE(prompts.size(), 2);
    }

    void helperFailsWithoutVetka()
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.remove(askpass::SocketEnvVar);
        QProcess helper;
        helper.setProcessEnvironment(env);
        helper.start(QStringLiteral(VETKA_ASKPASS_PATH), {QStringLiteral("Password: ")});
        QVERIFY(waitForExit(helper));
        QVERIFY(helper.exitCode() != 0);
    }
};

QTEST_GUILESS_MAIN(AskpassTest)
#include "tst_askpass.moc"
