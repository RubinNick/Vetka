#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// Two ways of looking at one file through time:
// - its history: the commits that changed it, also across renames;
// - blame: for every line of the file, the commit that last changed that line.
namespace vetka {

// One commit that changed the file.
struct FileCommit
{
    QString id;      // full 40-character commit id
    QString author;
    qint64 time = 0; // seconds since 1970, UTC
    QString subject;
    QString path;    // the name the file had in this commit
    QString oldPath; // set when this commit renamed the file: the name it had before
};

// "git log --follow": the commits that changed "path", newest first, at most "limit".
QStringList fileHistoryArguments(const QString &path, int limit);
QList<FileCommit> parseFileHistory(const QByteArray &output);

// What that commit changed in the file, as a diff.
QStringList fileCommitDiffArguments(const FileCommit &commit);

// What blame knows about a commit.
struct BlameCommit
{
    QString author;
    qint64 time = 0;
    QString subject;
    QString path;         // the name the file had in that commit
    QString previousId;   // the commit before it that touched the file; empty for the first one
    QString previousPath; // and the file's name there
};

struct BlameLine
{
    QString commitId; // 40 zeros for a line that is changed but not committed yet
    QString text;
};

struct Blame
{
    QList<BlameLine> lines;
    QHash<QString, BlameCommit> commits; // by commit id (a QHash is like a Dictionary in C#)
};

// "git blame" for "path" as it was in "commit"; an empty commit means the file as it is on disk.
QStringList blameArguments(const QString &path, const QString &commit = QString());
Blame parseBlame(const QByteArray &output);

// True for the id blame gives to lines that are not committed yet.
bool isUncommitted(const QString &commitId);

} // namespace vetka
