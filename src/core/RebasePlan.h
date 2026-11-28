#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace vetka {

// An interactive rebase rewrites a row of commits: the user decides for each one what happens
// to it and in which order they are applied.
enum class RebaseAction {
    Pick,   // keep the commit as it is
    Reword, // keep the changes, replace the message
    Squash, // join with the commit before it and keep both messages
    Fixup,  // join with the commit before it and forget this message
    Drop    // leave the commit out
};

struct RebaseStep {
    RebaseAction action = RebaseAction::Pick;
    QString id;
    QString subject;    // first line of the message, for the list
    QString author;
    QString message;    // the whole original message
    QString newMessage; // what the user typed for Reword
};

// "git log" arguments listing the commits a rebase would rewrite, oldest first: the commit
// "firstId" and everything after it up to the current commit. The output is read by parseLog().
// isRoot says that firstId is the very first commit of the repository (it has no parent).
QStringList rebaseCandidatesArguments(const QString &firstId, bool isRoot);
// The same commits with their whole messages; read by parseMessages().
QStringList rebaseMessagesArguments(const QString &firstId, bool isRoot);
QHash<QString, QString> parseMessages(const QByteArray &output); // commit id -> message

// Why a plan cannot be started, as a sentence for the user. Empty when the plan is fine.
enum class PlanProblem { None, NothingLeft, NothingToJoin, EmptyMessage };
PlanProblem planProblem(const QList<RebaseStep> &steps);
// How many commits remain after the rebase.
int resultingCommits(const QList<RebaseStep> &steps);

// What git needs to carry out a plan.
struct RebaseScript {
    QByteArray todo;            // the list of instructions git works through
    QList<QByteArray> messages; // messages[i] must be saved as the file messageFile(folder, i)
};
// "folder" is where the message files will be saved; it is written into the instructions.
RebaseScript buildRebaseScript(const QList<RebaseStep> &steps, const QString &folder);
QString rebaseMessageFile(const QString &folder, int index);

// The arguments that start the rebase. Git normally opens a text editor showing its own
// instruction list; "todoFile" (our list, already saved) is copied over it instead.
QStringList interactiveRebaseArguments(const QString &firstId, bool isRoot, const QString &todoFile);

} // namespace vetka
