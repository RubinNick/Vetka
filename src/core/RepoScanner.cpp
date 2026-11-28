#include "RepoScanner.h"

#include <QDir>
#include <QFileInfo>

namespace vetka {

namespace {

void scanInto(const QString &folder, int depthLeft, QStringList &found)
{
    if (RepoScanner::isRepository(folder)) {
        found.append(QDir::cleanPath(folder));
        return;
    }
    if (depthLeft <= 0)
        return;

    const QDir dir(folder);
    const QStringList children =
        dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
    for (const QString &child : children) {
        if (child.startsWith(QLatin1Char('.')) || child == QLatin1String("node_modules"))
            continue;
        scanInto(dir.filePath(child), depthLeft - 1, found);
    }
}

} // namespace

bool RepoScanner::isRepository(const QString &folder)
{
    // ".git" is a folder in a normal clone and a small file in worktrees and submodules.
    return QFileInfo::exists(QDir(folder).filePath(QStringLiteral(".git")));
}

QStringList RepoScanner::scan(const QString &root, int maxDepth)
{
    QStringList found;
    scanInto(root, maxDepth, found);
    return found;
}

} // namespace vetka
