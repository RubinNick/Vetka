#include "GitExecutable.h"

#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace vetka {

std::optional<GitInfo> GitExecutable::locate()
{
    const QString path = QStandardPaths::findExecutable(QStringLiteral("git"));
    if (path.isEmpty())
        return std::nullopt;

    // A short blocking call is fine here: it runs once at startup and returns in milliseconds.
    QProcess process;
    process.start(path, {QStringLiteral("--version")});
    if (!process.waitForFinished(5000) || process.exitCode() != 0)
        return std::nullopt;

    GitInfo info;
    info.path = path;
    info.version = parseVersion(QString::fromUtf8(process.readAllStandardOutput()));
    return info;
}

QVersionNumber GitExecutable::parseVersion(const QString &versionOutput)
{
    static const QRegularExpression pattern(QStringLiteral(R"((\d+)\.(\d+)(?:\.(\d+))?)"));
    const QRegularExpressionMatch match = pattern.match(versionOutput);
    if (!match.hasMatch())
        return {};
    return QVersionNumber(match.captured(1).toInt(), match.captured(2).toInt(),
                          match.captured(3).toInt());
}

} // namespace vetka
