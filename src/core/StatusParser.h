#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace vetka {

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
