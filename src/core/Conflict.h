#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

namespace vetka {

// When git cannot combine two changes to the same place, it writes both into the file, fenced
// by marker lines:
//
//     <<<<<<< HEAD
//     the lines as they are on the side git was standing on ("ours")
//     =======
//     the lines as they are on the side being brought in ("theirs")
//     >>>>>>> other-branch
//
// One such fenced part is a ConflictBlock.
struct ConflictBlock {
    qsizetype start = 0; // position of the "<<<<<<<" line in the text
    qsizetype end = 0;   // position just after the ">>>>>>>" line (and its line break)
    QString ours;        // the lines of each side, each with its line break
    QString theirs;
};

// Finds the conflict blocks in a text whose lines end with "\n". Blocks that are not closed
// properly are ignored.
QList<ConflictBlock> findConflicts(const QString &text);

enum class ConflictChoice { Ours, Theirs, Both };
// The lines that replace a block for a choice. "Both" puts ours first, then theirs.
QString resolvedLines(const ConflictBlock &block, ConflictChoice choice);

// A file as the editor works with it: text with "\n" line ends, plus what must be put back on
// saving so the file keeps its Windows line ends and its byte-order mark if it had them.
struct ConflictFile {
    bool readable = false; // false for binary files and text that is not UTF-8
    QString text;
    bool windowsLineEnds = false;
    bool byteOrderMark = false;
};
ConflictFile decodeConflictFile(const QByteArray &bytes);
QByteArray encodeConflictFile(const ConflictFile &file, const QString &text);

} // namespace vetka
