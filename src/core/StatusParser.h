#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <QStringList>

namespace vetka {

// One changed file. "index" is its state in the staging area and "work" its state in the working
// folder, as git's own letters: M modified, A added, D deleted, R renamed, ? untracked, U conflict,
// '.' unchanged.
struct StatusEntry {
    QString path;
    QChar index = QLatin1Char('.');
    QChar work = QLatin1Char('.');

    bool staged() const { return index != QLatin1Char('.') && index != QLatin1Char('?') && index != QLatin1Char('U'); }
    bool unstaged() const { return work != QLatin1Char('.'); }
};

// What the repository list and the tab header need to know about a working copy.
struct StatusSummary {
    QString branch;   // empty when HEAD is detached
    QString upstream; // empty when the branch tracks nothing
    QString headCommit;
    int ahead = 0;
    int behind = 0;
    int staged = 0;
    int unstaged = 0;
    int untracked = 0;
    int conflicted = 0;
    QList<StatusEntry> files;

    bool detached() const { return branch.isEmpty(); }
    int pending() const { return staged + unstaged + untracked + conflicted; }
};

// Parses the output of: git status --porcelain=v2 --branch -z
StatusSummary parseStatus(const QByteArray &output);

// The arguments that produce what parseStatus() reads.
inline QStringList statusArguments()
{
    return {QStringLiteral("status"), QStringLiteral("--porcelain=v2"), QStringLiteral("--branch"),
            QStringLiteral("-z")};
}

} // namespace vetka
