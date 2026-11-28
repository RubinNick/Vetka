#include "core/SshSettings.h"

#include <QProcess>
#include <QTemporaryDir>
#include <QtTest>

using namespace vetka;

namespace {

void writeFile(const QString &path, const QByteArray &content)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
}

} // namespace

class SshSettingsTest : public QObject {
    Q_OBJECT
private slots:
    void systemClientLeavesGitAlone()
    {
        SshConfig config;
        config.plinkPath = QStringLiteral("C:/tools/plink.exe"); // ignored while "System" is chosen
        QVERIFY(config.command().isEmpty());
    }

    void plinkPathIsQuoted()
    {
        SshConfig config;
        config.client = SshConfig::Client::Plink;
        config.plinkPath = QStringLiteral("C:\\Program Files\\PuTTY\\plink.exe");
        QCOMPARE(config.command(), QStringLiteral("\"C:/Program Files/PuTTY/plink.exe\" -batch"));
        config.plinkPath = QStringLiteral("  ");
        QVERIFY(config.command().isEmpty());
    }

    void customCommandIsUsedAsTyped()
    {
        SshConfig config;
        config.client = SshConfig::Client::Custom;
        config.customCommand = QStringLiteral(" ssh -i ~/.ssh/work_key ");
        QCOMPARE(config.command(), QStringLiteral("ssh -i ~/.ssh/work_key"));
    }

    void listsOnlyRealPublicKeys()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        writeFile(dir.filePath("id_ed25519.pub"), "ssh-ed25519 AAAAC3Nza alice@example.com work laptop\n");
        writeFile(dir.filePath("id_ed25519"), "private");
        writeFile(dir.filePath("orphan.pub"), "ssh-rsa AAAAB3Nza\n");
        writeFile(dir.filePath("notes.pub"), "this is not a key\n");
        writeFile(dir.filePath("known_hosts"), "example.com ssh-ed25519 AAAA\n");

        const QList<SshKey> keys = ssh::listKeys(dir.path());
        QCOMPARE(keys.size(), 2);
        QCOMPARE(keys.at(0).name, QStringLiteral("id_ed25519"));
        QCOMPARE(keys.at(0).type, QStringLiteral("ssh-ed25519"));
        QCOMPARE(keys.at(0).comment, QStringLiteral("alice@example.com work laptop"));
        QCOMPARE(keys.at(0).publicText, QStringLiteral("ssh-ed25519 AAAAC3Nza alice@example.com work laptop"));
        QVERIFY(keys.at(0).hasPrivateKey);
        QCOMPARE(keys.at(1).name, QStringLiteral("orphan"));
        QVERIFY(keys.at(1).comment.isEmpty());
        QVERIFY(!keys.at(1).hasPrivateKey);
    }

    void keygenCreatesAKeyPair()
    {
        const QString keygen = ssh::findKeygen(QString());
        if (keygen.isEmpty())
            QSKIP("ssh-keygen is not installed here");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath("id_test");

        QProcess process;
        process.start(keygen, ssh::keygenArguments(path, QStringLiteral("alice@example.com"), QString()));
        QVERIFY(process.waitForFinished(30000));
        QCOMPARE(process.exitCode(), 0);

        const QList<SshKey> keys = ssh::listKeys(dir.path());
        QCOMPARE(keys.size(), 1);
        QCOMPARE(keys.at(0).type, QStringLiteral("ssh-ed25519"));
        QCOMPARE(keys.at(0).comment, QStringLiteral("alice@example.com"));
        QVERIFY(keys.at(0).hasPrivateKey);
    }
};

QTEST_GUILESS_MAIN(SshSettingsTest)
#include "tst_sshsettings.moc"
