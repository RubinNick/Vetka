#pragma once

#include <QByteArray>

namespace vetka {

// "git diff" prints the changes of a file as a short header followed by blocks (git calls them
// hunks). Every block starts with a line like "@@ -10,6 +10,8 @@" and holds one changed place
// with a few unchanged lines around it.

// How many blocks the diff of one file has. 0 for a binary file or an empty diff.
int hunkCount(const QByteArray &diff);

// A patch with the file header and only the block number "index" (counted from 0). Feeding it
// to "git apply --cached" stages just that block. Empty when there is no such block.
// The bytes are passed through untouched, so line endings and text encoding stay as they are.
QByteArray hunkPatch(const QByteArray &diff, int index);

// How many lines the shown part of the diff has: everything from the first block header on.
// The file header above it ("diff --git", "index", "---", "+++") is not counted.
int shownLineCount(const QByteArray &diff);

// A patch that holds only the added and removed lines number "first" to "last" (both included,
// counted from 0 at the first block header, as shownLineCount() counts). The other changes of the
// same blocks are left out, so "git apply --cached" stages just the chosen lines.
//
// "reverse" must be true when the patch is going to be applied with --reverse (unstaging, or
// discarding from the file on disk): then the lines that are left out have to be treated the
// other way round.
//
// Empty when the range holds no changed line, or when the file is new or deleted as a whole
// (there git cannot take single lines).
QByteArray linesPatch(const QByteArray &diff, int first, int last, bool reverse);

} // namespace vetka
