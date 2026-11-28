#include "StatusParser.h"

#include <QList>

namespace vetka {

StatusSummary parseStatus(const QByteArray &output)
{
    StatusSummary summary;
    const QList<QByteArray> records = output.split('\0');

    for (qsizetype i = 0; i < records.size(); ++i) {
        const QByteArray &record = records.at(i);
        if (record.isEmpty())
            continue;

        if (record.startsWith("# branch.head ")) {
            const QString head = QString::fromUtf8(record.mid(14));
            summary.branch = head == QLatin1String("(detached)") ? QString() : head;
        } else if (record.startsWith("# branch.oid ")) {
            summary.headCommit = QString::fromLatin1(record.mid(13));
        } else if (record.startsWith("# branch.upstream ")) {
            summary.upstream = QString::fromUtf8(record.mid(18));
        } else if (record.startsWith("# branch.ab ")) {
            // "# branch.ab +2 -1"
            const QList<QByteArray> parts = record.mid(12).split(' ');
            if (parts.size() == 2) {
                summary.ahead = parts.at(0).mid(1).toInt();
                summary.behind = parts.at(1).mid(1).toInt();
            }
        } else if (record.startsWith("1 ") || record.startsWith("2 ")) {
            // "1 XY ..." where X is the staged state and Y the working tree state.
            if (record.size() >= 4) {
                if (record.at(2) != '.')
                    ++summary.staged;
                if (record.at(3) != '.')
                    ++summary.unstaged;
            }
            // A rename or copy is followed by one more record holding the original path.
            if (record.startsWith("2 "))
                ++i;
        } else if (record.startsWith("u ")) {
            ++summary.conflicted;
        } else if (record.startsWith("? ")) {
            ++summary.untracked;
        }
    }
    return summary;
}

} // namespace vetka
