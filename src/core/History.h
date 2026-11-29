#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace vetka {

// A name pointing at a commit: a branch, a branch on a remote, or a tag.
struct RefLabel {
    enum class Kind { LocalBranch, RemoteBranch, Tag, Head };
    Kind kind = Kind::LocalBranch;
    QString name;        // "main", "origin/main", "v1.0"
    bool current = false; // the branch that is checked out
};

struct Commit {
    QString id;
    QStringList parents;
    QString author;
    qint64 time = 0; // seconds since 1970, UTC
    QList<RefLabel> refs;
    QString subject;
};

// The arguments for "git log" that produce what parseLog() reads. Newest commits first.
// "ref" picks whose history: empty for all branches and tags together, "HEAD" for what is checked
// out, or a full name such as "refs/heads/main" or "refs/remotes/origin/main" for one branch
// (looking at it this way does not switch to it).
QStringList logArguments(int limit, const QString &ref = QString());
QList<Commit> parseLog(const QByteArray &output);

// Where a history search looks.
enum class SearchField {
    Message, // the commit message
    Author,  // the author's name or e-mail
    File,    // the path of a changed file
    Content  // text that a commit added or removed inside a file
};
// The arguments for "git log" that list only the commits matching the text. The output has the
// same shape as for logArguments(), so parseLog() reads it.
QStringList searchArguments(SearchField field, const QString &text, int limit);

// Arguments for git commands that act on one commit of the history.
// Cherry-pick: repeat the commit's changes on top of the current branch.
QStringList cherryPickArguments(const Commit &commit);
// Revert: add a new commit that undoes the commit's changes.
QStringList revertArguments(const Commit &commit);
// Reset: move the current branch back (or forward) to a commit.
enum class ResetMode {
    Soft,  // the changes of the dropped commits stay staged
    Mixed, // they stay in the files, unstaged
    Hard   // they are thrown away, together with all uncommitted changes
};
QStringList resetArguments(ResetMode mode, const QString &commitId);

// Rebase: take the commits that only the current branch has and repeat them on top of "onto"
// (a branch name or a commit id), so the history becomes one straight line.
QStringList rebaseArguments(const QString &onto);
// Goes on with a rebase that stopped on conflicts, after they were resolved and staged.
QStringList rebaseContinueArguments();

// For files in conflict: take one whole side of the file. "ours" is the side git was standing on
// when the conflict happened, "theirs" the side being brought in. Run "git add" on the files
// afterwards to mark them resolved.
QStringList takeConflictSideArguments(bool ours, const QStringList &paths);

// One piece of a branch line inside a history row. A row is split into an upper and a lower
// half; a piece goes from one lane at the edge of the row to another lane at its middle.
struct GraphLine {
    int from = 0; // lane at the top edge (upper half) or at the middle (lower half)
    int to = 0;   // lane at the middle (upper half) or at the bottom edge (lower half)
    int color = 0;
    bool upper = true;
};

struct GraphRow {
    int lane = 0;  // where the commit's dot sits
    int color = 0;
    int width = 1; // number of lanes this row uses
    QList<GraphLine> lines;
};

// Decides in which lane every commit is drawn and which lines connect it to its parents.
// The result has one entry per commit, in the same order.
QList<GraphRow> layoutGraph(const QList<Commit> &commits);

// A file changed by a commit, from: git show --format= --name-status -z
struct ChangedFile {
    QChar status; // M, A, D, R, C, T
    QString path;
};
QList<ChangedFile> parseNameStatus(const QByteArray &output);

} // namespace vetka
