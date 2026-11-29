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

int shownLineCount(const QByteArray &diff)
{
    const QList<qsizetype> starts = hunkStarts(diff);
    if (starts.isEmpty())
        return 0;
    const QByteArray shown = diff.mid(starts.first());
    return int(shown.count('\n')) + (shown.endsWith('\n') ? 0 : 1);
}

QByteArray linesPatch(const QByteArray &diff, int first, int last, bool reverse)
{
    const QList<qsizetype> starts = hunkStarts(diff);
    if (starts.isEmpty() || first > last)
        return {};
    const QByteArray header = diff.left(starts.first());
    if (header.contains("\nnew file mode ") || header.contains("\ndeleted file mode "))
        return {};

    QByteArray patch = header;
    bool anything = false;
    int lineNumber = 0;  // position in the shown diff, to compare with first..last
    qint64 shift = 0;    // how far the blocks already written moved the lines below them

    for (qsizetype h = 0; h < starts.size(); ++h) {
        const qsizetype begin = starts.at(h);
        const qsizetype end = h + 1 < starts.size() ? starts.at(h + 1) : diff.size();
        // Cut the block into lines, each keeping its own line end (so "\r\n" files stay intact).
        QList<QByteArray> lines;
        for (qsizetype at = begin; at < end;) {
            const qsizetype lineEnd = diff.indexOf('\n', at);
            const qsizetype next = (lineEnd < 0 || lineEnd >= end) ? end : lineEnd + 1;
            lines.append(diff.mid(at, next - at));
            at = next;
        }

        // The header "@@ -oldStart,oldCount +newStart,newCount @@ optional text".
        const QByteArray head = lines.first();
        const qsizetype minus = head.indexOf('-');
        const qsizetype plus = head.indexOf('+', minus);
        const qsizetype close = head.indexOf(" @@", plus);
        if (minus < 0 || plus < 0 || close < 0)
            return {};
        const qint64 oldStart = head.mid(minus + 1, plus - minus - 1).split(',').first().trimmed().toLongLong();
        const qint64 newStart = head.mid(plus + 1, close - plus - 1).split(',').first().trimmed().toLongLong();
        const QByteArray tail = head.mid(close + 3); // " optional text" and the line end
        ++lineNumber;

        QByteArray body;
        qint64 oldCount = 0;
        qint64 newCount = 0;
        bool chosenHere = false;
        bool previousKept = true;
        for (qsizetype i = 1; i < lines.size(); ++i, ++lineNumber) {
            QByteArray line = lines.at(i);
            const char sign = line.isEmpty() ? ' ' : line.at(0);
            const bool chosen = lineNumber >= first && lineNumber <= last;
            if (sign == '\\') {
                // "\ No newline at end of file" describes the line before it and shares its fate.
                if (previousKept)
                    body += line;
                continue;
            }
            if (sign == '+' || sign == '-') {
                if (chosen) {
                    chosenHere = true;
                } else {
                    // A change that is left out. Seen from the file the patch is applied to, it
                    // either does not exist yet (drop the line) or is already there (plain line).
                    const bool exists = reverse ? sign == '+' : sign == '-';
                    if (!exists) {
                        previousKept = false;
                        continue;
                    }
                    line[0] = ' ';
                }
            }
            previousKept = true;
            const char kept = line.isEmpty() ? ' ' : line.at(0);
            oldCount += kept != '+' ? 1 : 0;
            newCount += kept != '-' ? 1 : 0;
            body += line;
        }
        if (!chosenHere)
            continue;

        // Line numbers: one side is the file as it is now and keeps its numbers; the other side
        // moves by what the blocks above added or removed.
        const qint64 from = reverse ? newStart - shift : oldStart;
        const qint64 to = reverse ? newStart : oldStart + shift;
        patch += "@@ -" + QByteArray::number(from) + ',' + QByteArray::number(oldCount) + " +"
                 + QByteArray::number(to) + ',' + QByteArray::number(newCount) + " @@" + tail;
        patch += body;
        shift += newCount - oldCount;
        anything = true;
    }
    return anything ? patch : QByteArray();
}

} // namespace vetka
