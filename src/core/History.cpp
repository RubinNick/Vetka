#include "History.h"

namespace vetka {

namespace {

const char FieldSeparator = '\x1f';

QList<RefLabel> parseDecoration(const QString &text)
{
    QList<RefLabel> refs;
    if (text.isEmpty())
        return refs;
    QString current;
    const QStringList parts = text.split(QStringLiteral(", "));
    for (QString part : parts) {
        RefLabel ref;
        if (part.startsWith(QLatin1String("HEAD -> "))) {
            part = part.mid(8);
            ref.current = true;
        }
        if (part == QLatin1String("HEAD")) {
            ref.kind = RefLabel::Kind::Head; // detached: HEAD points straight at the commit
            ref.name = part;
            ref.current = true;
        } else if (part.startsWith(QLatin1String("tag: refs/tags/"))) {
            ref.kind = RefLabel::Kind::Tag;
            ref.name = part.mid(15);
        } else if (part.startsWith(QLatin1String("refs/heads/"))) {
            ref.kind = RefLabel::Kind::LocalBranch;
            ref.name = part.mid(11);
        } else if (part.startsWith(QLatin1String("refs/remotes/"))) {
            ref.kind = RefLabel::Kind::RemoteBranch;
            ref.name = part.mid(13);
            if (ref.name.endsWith(QLatin1String("/HEAD")))
                continue; // "origin/HEAD" only repeats the remote's default branch
        } else {
            continue; // stashes and other special names are not shown in the history
        }
        refs.append(ref);
    }
    return refs;
}

} // namespace

namespace {

// The part every history read shares. "limit" caps how many commits git prints.
QStringList baseLogArguments(int limit)
{
    return {QStringLiteral("log"),
            // Stashes are stored as hidden commits; they have their own list in the sidebar.
            QStringLiteral("--exclude=refs/stash"),
            QStringLiteral("--all"),
            QStringLiteral("--date-order"),
            QStringLiteral("-n"),
            QString::number(limit),
            QStringLiteral("-z"),
            QStringLiteral("--decorate=full"),
            QStringLiteral("--format=%H%x1f%P%x1f%an%x1f%at%x1f%D%x1f%s")};
}

} // namespace

QStringList logArguments(int limit, const QString &ref)
{
    QStringList args = baseLogArguments(limit);
    if (!ref.isEmpty()) {
        // One starting point instead of "everything".
        args.removeAll(QStringLiteral("--exclude=refs/stash"));
        args.removeAll(QStringLiteral("--all"));
        // "--" ends the list of names, so git never mistakes the name for a file.
        args << ref << QStringLiteral("--");
    }
    return args;
}

QStringList searchArguments(SearchField field, const QString &text, int limit)
{
    QStringList args = baseLogArguments(limit);
    // -i: upper and lower case count as the same. --fixed-strings: the text is taken as typed,
    // so a dot or a bracket has no special meaning.
    args << QStringLiteral("-i");
    switch (field) {
    case SearchField::Message:
        args << QStringLiteral("--fixed-strings") << QStringLiteral("--grep=") + text;
        break;
    case SearchField::Author:
        args << QStringLiteral("--fixed-strings") << QStringLiteral("--author=") + text;
        break;
    case SearchField::Content:
        // -S finds commits that added or removed the text somewhere in a file.
        args << QStringLiteral("-S") + text;
        break;
    case SearchField::File:
        // Everything after "--" is a file pattern. "icase" ignores case, and the stars let the
        // text sit anywhere in the path, folders included.
        args << QStringLiteral("--") << QStringLiteral(":(icase)*") + text + QLatin1Char('*');
        break;
    }
    return args;
}

namespace {

// A merge commit has several parents, and git must be told against which one to compute "the
// changes of the commit". "-m 1" picks the first parent: the branch that was merged into.
QStringList mainlineOption(const Commit &commit)
{
    return commit.parents.size() > 1 ? QStringList{QStringLiteral("-m"), QStringLiteral("1")} : QStringList();
}

} // namespace

QStringList cherryPickArguments(const Commit &commit)
{
    return QStringList{QStringLiteral("cherry-pick")} + mainlineOption(commit) + QStringList{commit.id};
}

QStringList revertArguments(const Commit &commit)
{
    // --no-edit: use git's standard message instead of opening a text editor.
    return QStringList{QStringLiteral("revert"), QStringLiteral("--no-edit")} + mainlineOption(commit)
           + QStringList{commit.id};
}

QStringList resetArguments(ResetMode mode, const QString &commitId)
{
    const QString option = mode == ResetMode::Soft ? QStringLiteral("--soft")
                           : mode == ResetMode::Hard ? QStringLiteral("--hard") : QStringLiteral("--mixed");
    return {QStringLiteral("reset"), option, commitId};
}

QStringList rebaseArguments(const QString &onto)
{
    return {QStringLiteral("rebase"), onto};
}

QStringList rebaseContinueArguments()
{
    // Git would open a text editor to confirm the commit message; "core.editor=true" replaces the
    // editor with a program that does nothing, so the message is kept as it is.
    return {QStringLiteral("-c"), QStringLiteral("core.editor=true"), QStringLiteral("rebase"),
            QStringLiteral("--continue")};
}

QStringList takeConflictSideArguments(bool ours, const QStringList &paths)
{
    return QStringList{QStringLiteral("checkout"), ours ? QStringLiteral("--ours") : QStringLiteral("--theirs"),
                       QStringLiteral("--")} + paths;
}

QList<Commit> parseLog(const QByteArray &output)
{
    QList<Commit> commits;
    const QList<QByteArray> records = output.split('\0');
    for (const QByteArray &record : records) {
        const QList<QByteArray> fields = record.split(FieldSeparator);
        if (fields.size() < 6)
            continue;
        Commit commit;
        commit.id = QString::fromLatin1(fields.at(0)).trimmed();
        commit.parents = QString::fromLatin1(fields.at(1)).split(QLatin1Char(' '), Qt::SkipEmptyParts);
        commit.author = QString::fromUtf8(fields.at(2));
        commit.time = fields.at(3).toLongLong();
        commit.refs = parseDecoration(QString::fromUtf8(fields.at(4)));
        // A subject may itself contain the separator character; keep everything after field 5.
        commit.subject = QString::fromUtf8(fields.mid(5).join(FieldSeparator));
        commits.append(commit);
    }
    return commits;
}

QList<GraphRow> layoutGraph(const QList<Commit> &commits)
{
    // Each lane remembers which commit it is waiting for further down the list.
    struct Lane {
        QString waitingFor; // empty: the lane is free
        int color = 0;
    };
    QList<Lane> lanes;
    int nextColor = 0;

    const auto freeLane = [&lanes]() {
        for (int i = 0; i < lanes.size(); ++i) {
            if (lanes.at(i).waitingFor.isEmpty())
                return i;
        }
        lanes.append(Lane());
        return static_cast<int>(lanes.size()) - 1;
    };
    const auto laneWaitingFor = [&lanes](const QString &id) {
        for (int i = 0; i < lanes.size(); ++i) {
            if (lanes.at(i).waitingFor == id)
                return i;
        }
        return -1;
    };

    QList<GraphRow> rows;
    rows.reserve(commits.size());
    for (const Commit &commit : commits) {
        GraphRow row;

        // Upper half: lines arriving from the rows above.
        int lane = laneWaitingFor(commit.id);
        if (lane < 0) {
            // Nothing above points here: this commit is the tip of a branch.
            lane = freeLane();
            lanes[lane].color = nextColor++;
        }
        row.lane = lane;
        row.color = lanes.at(lane).color;
        for (int i = 0; i < lanes.size(); ++i) {
            const Lane &other = lanes.at(i);
            if (i == lane || other.waitingFor.isEmpty())
                continue;
            if (other.waitingFor == commit.id)
                row.lines.append({i, lane, other.color, true}); // a second child joins here
            else
                row.lines.append({i, i, other.color, true}); // an unrelated branch passes by
        }
        if (lanes.at(lane).waitingFor == commit.id)
            row.lines.append({lane, lane, row.color, true});

        // Lanes that were waiting for this commit are done.
        for (Lane &other : lanes) {
            if (other.waitingFor == commit.id)
                other.waitingFor.clear();
        }

        // Lower half: unrelated branches continue, then the lines to this commit's parents.
        for (int i = 0; i < lanes.size(); ++i) {
            if (!lanes.at(i).waitingFor.isEmpty())
                row.lines.append({i, i, lanes.at(i).color, false});
        }
        for (qsizetype p = 0; p < commit.parents.size(); ++p) {
            const QString &parent = commit.parents.at(p);
            int target = laneWaitingFor(parent);
            // For the first parent the line prefers to go straight down. It only bends when a
            // lane further left already leads to that parent.
            if (target >= 0 && (p > 0 || target < lane)) {
                // Another branch already leads to this parent: join it.
                row.lines.append({lane, target, p == 0 ? row.color : lanes.at(target).color, false});
                continue;
            }
            if (p == 0) {
                target = lane; // the first parent continues straight down
                lanes[target].color = row.color;
            } else {
                target = freeLane(); // a merged branch opens a lane of its own
                lanes[target].color = nextColor++;
            }
            lanes[target].waitingFor = parent;
            row.lines.append({lane, target, lanes.at(target).color, false});
        }

        // Free lanes at the right edge are dropped so the graph stays narrow.
        while (!lanes.isEmpty() && lanes.last().waitingFor.isEmpty())
            lanes.removeLast();

        int width = lane + 1;
        for (const GraphLine &line : std::as_const(row.lines))
            width = qMax(width, qMax(line.from, line.to) + 1);
        row.width = width;
        rows.append(row);
    }
    return rows;
}

QList<ChangedFile> parseNameStatus(const QByteArray &output)
{
    QList<ChangedFile> files;
    const QList<QByteArray> parts = output.split('\0');
    for (qsizetype i = 0; i + 1 < parts.size(); ++i) {
        const QByteArray status = parts.at(i).trimmed();
        if (status.isEmpty())
            continue;
        const char letter = status.at(0);
        // Renames and copies list the old path first, then the new one.
        if ((letter == 'R' || letter == 'C') && i + 2 < parts.size())
            ++i;
        files.append({QLatin1Char(letter), QString::fromUtf8(parts.at(i + 1))});
        ++i;
    }
    return files;
}

} // namespace vetka
