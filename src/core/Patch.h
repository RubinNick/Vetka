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

} // namespace vetka
