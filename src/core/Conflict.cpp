#include "Conflict.h"

namespace vetka {

namespace {

// True when the line that starts at "from" begins with seven copies of the marker character
// followed by a space or the end of the line.
bool isMarker(const QString &text, qsizetype from, qsizetype lineEnd, QChar character)
{
    if (lineEnd - from < 7)
        return false;
    for (int i = 0; i < 7; ++i) {
        if (text.at(from + i) != character)
            return false;
    }
    return lineEnd - from == 7 || text.at(from + 7) == QLatin1Char(' ');
}

} // namespace

QList<ConflictBlock> findConflicts(const QString &text)
{
    QList<ConflictBlock> blocks;
    enum class Part { Outside, Ours, Base, Theirs } part = Part::Outside;
    ConflictBlock block;
    qsizetype lineStart = 0;
    while (lineStart < text.size()) {
        qsizetype lineEnd = text.indexOf(QLatin1Char('\n'), lineStart);
        const qsizetype next = lineEnd < 0 ? text.size() : lineEnd + 1; // start of the next line
        if (lineEnd < 0)
            lineEnd = text.size();
        const QString line = text.mid(lineStart, next - lineStart);

        if (isMarker(text, lineStart, lineEnd, QLatin1Char('<'))) {
            // A new block starts; an unfinished one before it is dropped.
            part = Part::Ours;
            block = ConflictBlock();
            block.start = lineStart;
        } else if (part == Part::Ours && isMarker(text, lineStart, lineEnd, QLatin1Char('|'))) {
            // Some git settings add a third part: the lines before either change. It is skipped.
            part = Part::Base;
        } else if ((part == Part::Ours || part == Part::Base) && lineEnd - lineStart == 7
                   && isMarker(text, lineStart, lineEnd, QLatin1Char('='))) {
            part = Part::Theirs;
        } else if (part == Part::Theirs && isMarker(text, lineStart, lineEnd, QLatin1Char('>'))) {
            block.end = next;
            blocks.append(block);
            part = Part::Outside;
        } else if (part == Part::Ours) {
            block.ours += line;
        } else if (part == Part::Theirs) {
            block.theirs += line;
        }
        lineStart = next;
    }
    return blocks;
}

QString resolvedLines(const ConflictBlock &block, ConflictChoice choice)
{
    switch (choice) {
    case ConflictChoice::Ours:
        return block.ours;
    case ConflictChoice::Theirs:
        return block.theirs;
    case ConflictChoice::Both:
        break;
    }
    // If "ours" is the end of the file without a final line break, add one before "theirs".
    QString both = block.ours;
    if (!both.isEmpty() && !both.endsWith(QLatin1Char('\n')) && !block.theirs.isEmpty())
        both += QLatin1Char('\n');
    return both + block.theirs;
}

ConflictFile decodeConflictFile(const QByteArray &bytes)
{
    ConflictFile file;
    QByteArray content = bytes;
    if (content.startsWith("\xEF\xBB\xBF")) {
        file.byteOrderMark = true;
        content.remove(0, 3);
    }
    if (content.contains('\0'))
        return file; // binary
    const QString text = QString::fromUtf8(content);
    if (text.toUtf8() != content)
        return file; // not UTF-8: saving would damage the file
    file.windowsLineEnds = text.contains(QLatin1String("\r\n"));
    file.text = text;
    if (file.windowsLineEnds) {
        file.text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
        // A file that mixes both kinds of line ends cannot be put back exactly.
        if (encodeConflictFile(file, file.text) != bytes)
            return file;
    }
    file.readable = true;
    return file;
}

QByteArray encodeConflictFile(const ConflictFile &file, const QString &text)
{
    QString out = text;
    if (file.windowsLineEnds)
        out.replace(QLatin1String("\n"), QLatin1String("\r\n"));
    QByteArray bytes = out.toUtf8();
    if (file.byteOrderMark)
        bytes.prepend("\xEF\xBB\xBF");
    return bytes;
}

} // namespace vetka
