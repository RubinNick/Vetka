#include "SshSettings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace vetka {

namespace {

// Git hands the command to a shell, so a path with spaces must be wrapped in quotes. Forward
// slashes work on Windows too and avoid the shell reading "\" as an escape sign.
QString quoted(const QString &path)
{
    QString clean = path;
    clean.replace(QLatin1Char('\\'), QLatin1Char('/'));
    clean.replace(QLatin1Char('"'), QLatin1String("\\\""));
    return QLatin1Char('"') + clean + QLatin1Char('"');
}

} // namespace

QString SshConfig::command() const
{
    switch (client) {
    case Client::Plink:
        // "-batch": never wait for an answer on a console window that does not exist.
        return plinkPath.trimmed().isEmpty() ? QString() : quoted(plinkPath.trimmed()) + QStringLiteral(" -batch");
    case Client::Custom:
        return customCommand.trimmed();
    case Client::System:
        break;
    }
    return QString();
}

SshConfig SshConfig::load()
{
    const QSettings settings;
    SshConfig config;
    const QString client = settings.value(QStringLiteral("ssh/client")).toString();
    if (client == QLatin1String("plink"))
        config.client = Client::Plink;
    else if (client == QLatin1String("custom"))
        config.client = Client::Custom;
    config.plinkPath = settings.value(QStringLiteral("ssh/plinkPath")).toString();
    config.customCommand = settings.value(QStringLiteral("ssh/customCommand")).toString();
    return config;
}

void SshConfig::save() const
{
    QSettings settings;
    settings.setValue(QStringLiteral("ssh/client"), client == Client::Plink    ? QStringLiteral("plink")
                                                    : client == Client::Custom ? QStringLiteral("custom")
                                                                               : QStringLiteral("system"));
    settings.setValue(QStringLiteral("ssh/plinkPath"), plinkPath);
    settings.setValue(QStringLiteral("ssh/customCommand"), customCommand);
}

namespace ssh {

QString defaultKeyFolder()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::HomeLocation)).filePath(QStringLiteral(".ssh"));
}

SshKey readPublicKey(const QString &publicPath)
{
    SshKey key;
    key.publicPath = publicPath;
    const QFileInfo info(publicPath);
    key.name = info.completeBaseName(); // "id_ed25519.pub" -> "id_ed25519"
    key.hasPrivateKey = QFileInfo::exists(info.dir().filePath(key.name));

    QFile file(publicPath);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 64 * 1024)
        return key;
    const QString line = QString::fromUtf8(file.readLine()).trimmed();
    // A public key line reads: type, the key itself, then an optional comment.
    const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (parts.size() < 2)
        return key;
    const QString type = parts.at(0);
    if (!type.startsWith(QLatin1String("ssh-")) && !type.startsWith(QLatin1String("ecdsa-"))
        && !type.startsWith(QLatin1String("sk-")))
        return key;
    key.type = type;
    key.comment = parts.mid(2).join(QLatin1Char(' '));
    key.publicText = line;
    return key;
}

QList<SshKey> listKeys(const QString &folder)
{
    QList<SshKey> keys;
    const QStringList files = QDir(folder).entryList({QStringLiteral("*.pub")}, QDir::Files, QDir::Name);
    for (const QString &file : files) {
        const SshKey key = readPublicKey(QDir(folder).filePath(file));
        if (!key.type.isEmpty())
            keys.append(key);
    }
    return keys;
}

QString findKeygen(const QString &gitPath)
{
    const QString onPath = QStandardPaths::findExecutable(QStringLiteral("ssh-keygen"));
    if (!onPath.isEmpty())
        return onPath;
#ifdef Q_OS_WIN
    QStringList candidates;
    if (!gitPath.isEmpty()) {
        // Git for Windows: <root>/cmd/git.exe or <root>/bin/git.exe, tools in <root>/usr/bin.
        QDir root = QFileInfo(gitPath).dir();
        root.cdUp();
        candidates << root.filePath(QStringLiteral("usr/bin/ssh-keygen.exe"));
    }
    const QString windows = QString::fromLocal8Bit(qgetenv("SystemRoot"));
    if (!windows.isEmpty())
        candidates << QDir(windows).filePath(QStringLiteral("System32/OpenSSH/ssh-keygen.exe"));
    for (const QString &candidate : std::as_const(candidates)) {
        if (QFileInfo::exists(candidate))
            return candidate;
    }
#else
    Q_UNUSED(gitPath);
#endif
    return QString();
}

QStringList keygenArguments(const QString &privatePath, const QString &comment, const QString &passphrase)
{
    return {QStringLiteral("-q"),
            QStringLiteral("-t"), QStringLiteral("ed25519"),
            QStringLiteral("-C"), comment,
            QStringLiteral("-N"), passphrase,
            QStringLiteral("-f"), QDir::toNativeSeparators(privatePath)};
}

} // namespace ssh

} // namespace vetka
