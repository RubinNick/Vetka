#pragma once

#include <QString>
#include <QVersionNumber>

#include <optional>

namespace vetka {

struct GitInfo {
    QString path;
    QVersionNumber version;
};

// Finds the installed git and reads its version.
class GitExecutable {
public:
    // Oldest git that Vetka supports.
    static QVersionNumber minimumVersion() { return QVersionNumber(2, 40); }

    // Returns nothing when git is not installed or does not answer.
    static std::optional<GitInfo> locate();

    // Reads "2.43.0" out of "git version 2.43.0.windows.1".
    static QVersionNumber parseVersion(const QString &versionOutput);
};

} // namespace vetka
