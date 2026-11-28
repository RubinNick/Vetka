#include "Patch.h"

#include <QList>

namespace vetka {

namespace {

// The positions in the diff where a block starts: every line that begins with "@@ ".
QList<qsizetype> hunkStarts(const QByteArray &diff)
{
    QList<qsizetype> starts;
    qsizetype lineStart = 0;
    while (lineStart < diff.size()) {
        if (diff.mid(lineStart, 3) == "@@ ")
            starts.append(lineStart);
        const qsizetype end = diff.indexOf('\n', lineStart);
        if (end < 0)
            break;
        lineStart = end + 1;
    }
    return starts;
}

} // namespace

int hunkCount(const QByteArray &diff)
{
    return int(hunkStarts(diff).size());
}

QByteArray hunkPatch(const QByteArray &diff, int index)
{
    const QList<qsizetype> starts = hunkStarts(diff);
    if (index < 0 || index >= starts.size())
        return {};
    const qsizetype begin = starts.at(index);
    const qsizetype end = index + 1 < starts.size() ? starts.at(index + 1) : diff.size();
    // Header (everything before the first block) + the one block.
    return diff.left(starts.first()) + diff.mid(begin, end - begin);
}

} // namespace vetka
