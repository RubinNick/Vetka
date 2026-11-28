#pragma once

#include <QString>
#include <QStringList>

namespace vetka {

// Finds Git repositories below a folder, for "Scan folder" on the new tab page.
class RepoScanner {
public:
    // Looks at root itself and at most maxDepth folder levels below it. It does not look
    // inside a repository it has found, and it skips hidden folders and node_modules.
    // This can take a while on a large disk, so call it from a background thread.
    static QStringList scan(const QString &root, int maxDepth = 4);

    // True when the folder is the top of a working copy (it holds a ".git" entry).
    static bool isRepository(const QString &folder);
};

} // namespace vetka
