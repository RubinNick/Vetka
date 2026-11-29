#include "FileHistory.h"

namespace vetka {

namespace {

// Characters that cannot appear in the text git prints, used to cut the output apart safely:
// 0x1e starts a commit, 0x1f separates its fields.
const char RecordStart = '\x1e';
const char FieldEnd = '\x1f';

} // namespace

QStringList fileHistoryArguments(const QString &path, int limit)
{
    return {QStringLiteral("-c"),
            QStringLiteral("core.quotePath=false"), // print names with non-English letters as they are
            QStringLiteral("log"),
            QStringLiteral("--follow"), // keep going when the file was renamed
            QStringLiteral("-M"),
            QStringLiteral("-n"),
            QString::number(limit),
            QStringLiteral("--name-status"), // after each commit: what happened to the file, and its name
            QStringLiteral("--format=%x1e%H%x1f%an%x1f%at%x1f%s%x1f"),
            QStringLiteral("--"),
            path};
}

QList<FileCommit> parseFileHistory(const QByteArray &output)
{
    QList<FileCommit> commits;
    for (const QByteArray &record : output.split(RecordStart)) {
        const QList<QByteArray> fields = record.split(FieldEnd);
        if (fields.size() < 5)
            continue;
        FileCommit commit;
        commit.id = QString::fromLatin1(fields.at(0)).trimmed();
        commit.author = QString::fromUtf8(fields.at(1));
        commit.time = fields.at(2).toLongLong();
        commit.subject = QString::fromUtf8(fields.at(3));
        // The rest is the name line, for example "M<TAB>src/a.cpp" or "R096<TAB>old.cpp<TAB>new.cpp".
        for (const QByteArray &line : fields.at(4).split('\n')) {
            const QList<QByteArray> parts = line.trimmed().split('\t');
            if (parts.size() < 2)
                continue;
            commit.path = QString::fromUtf8(parts.last());
            if (parts.size() >= 3 && (parts.first().startsWith('R') || parts.first().startsWith('C')))
                commit.oldPath = QString::fromUtf8(parts.at(1));
            break;
        }
        if (!commit.id.isEmpty() && !commit.path.isEmpty())
            commits.append(commit);
    }
    return commits;
}

QStringList fileCommitDiffArguments(const FileCommit &commit)
{
    QStringList args = {QStringLiteral("show"), QStringLiteral("--format="), QStringLiteral("--no-color"),
                        QStringLiteral("--no-ext-diff"), QStringLiteral("-M"), commit.id, QStringLiteral("--"),
                        commit.path};
    // With both names git can show a rename as "renamed, and these lines changed".
    if (!commit.oldPath.isEmpty())
        args << commit.oldPath;
    return args;
}

QStringList blameArguments(const QString &path, const QString &commit)
{
    // --porcelain is the form meant for programs: for each line the commit id, and the details
    // of a commit the first time it appears.
    QStringList args = {QStringLiteral("blame"), QStringLiteral("--porcelain")};
    if (!commit.isEmpty())
        args << commit;
    args << QStringLiteral("--") << path;
    return args;
}

Blame parseBlame(const QByteArray &output)
{
    Blame blame;
    QString current; // the commit the lines being read belong to
    qsizetype at = 0;
    while (at < output.size()) {
        qsizetype end = output.indexOf('\n', at);
        if (end < 0)
            end = output.size();
        const QByteArray line = output.mid(at, end - at);
        at = end + 1;

        if (line.startsWith('\t')) {
            // The line of the file itself. A trailing "\r" is the Windows line end.
            QByteArray text = line.mid(1);
            if (text.endsWith('\r'))
                text.chop(1);
            blame.lines.append(BlameLine{current, QString::fromUtf8(text)});
            continue;
        }
        const qsizetype space = line.indexOf(' ');
        const QByteArray key = space < 0 ? line : line.left(space);
        const QByteArray value = space < 0 ? QByteArray() : line.mid(space + 1);
        if (key.size() == 40 && !key.contains('-')) {
            // "<commit id> <line then> <line now> [<count>]": the lines that follow are this commit's.
            current = QString::fromLatin1(key);
            if (!blame.commits.contains(current))
                blame.commits.insert(current, BlameCommit());
            continue;
        }
        if (current.isEmpty())
            continue;
        BlameCommit &commit = blame.commits[current]; // a reference: changes go into the table
        if (key == "author")
            commit.author = QString::fromUtf8(value);
        else if (key == "author-time")
            commit.time = value.toLongLong();
        else if (key == "summary")
            commit.subject = QString::fromUtf8(value);
        else if (key == "filename")
            commit.path = QString::fromUtf8(value);
        else if (key == "previous") {
            const qsizetype cut = value.indexOf(' ');
            commit.previousId = QString::fromLatin1(cut < 0 ? value : value.left(cut));
            commit.previousPath = cut < 0 ? QString() : QString::fromUtf8(value.mid(cut + 1));
        }
    }
    return blame;
}

bool isUncommitted(const QString &commitId)
{
    return commitId.count(QLatin1Char('0')) == commitId.size();
}

} // namespace vetka
