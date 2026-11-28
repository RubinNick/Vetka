#include "RebasePlan.h"

namespace vetka {

namespace {

// The commits to rewrite, as git writes a range: "everything after the parent of firstId".
QStringList rangeArguments(const QString &firstId, bool isRoot)
{
    return {isRoot ? QStringLiteral("HEAD") : firstId + QStringLiteral("~1..HEAD")};
}

// Puts a path into single quotes for the small shell commands git runs. Git brings its own
// shell on every system, also on Windows, and that shell wants forward slashes.
QString shellQuoted(QString path)
{
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    path.replace(QLatin1Char('\''), QLatin1String("'\\''"));
    return QLatin1Char('\'') + path + QLatin1Char('\'');
}

} // namespace

QStringList rebaseCandidatesArguments(const QString &firstId, bool isRoot)
{
    return QStringList{QStringLiteral("log"), QStringLiteral("--reverse"), QStringLiteral("--topo-order"),
                       QStringLiteral("-z"), QStringLiteral("--format=%H%x1f%P%x1f%an%x1f%at%x1f%x1f%s")}
           + rangeArguments(firstId, isRoot);
}

QStringList rebaseMessagesArguments(const QString &firstId, bool isRoot)
{
    return QStringList{QStringLiteral("log"), QStringLiteral("-z"), QStringLiteral("--format=%H%x1f%B")}
           + rangeArguments(firstId, isRoot);
}

QHash<QString, QString> parseMessages(const QByteArray &output)
{
    QHash<QString, QString> messages;
    const QList<QByteArray> records = output.split('\0');
    for (const QByteArray &record : records) {
        const qsizetype cut = record.indexOf('\x1f');
        if (cut > 0)
            messages.insert(QString::fromUtf8(record.left(cut)).trimmed(),
                            QString::fromUtf8(record.mid(cut + 1)).trimmed());
    }
    return messages;
}

PlanProblem planProblem(const QList<RebaseStep> &steps)
{
    bool haveCommit = false; // a commit that a Squash or Fixup could join
    for (const RebaseStep &step : steps) {
        switch (step.action) {
        case RebaseAction::Drop:
            break;
        case RebaseAction::Squash:
        case RebaseAction::Fixup:
            if (!haveCommit)
                return PlanProblem::NothingToJoin;
            break;
        case RebaseAction::Reword:
            if (step.newMessage.trimmed().isEmpty())
                return PlanProblem::EmptyMessage;
            haveCommit = true;
            break;
        case RebaseAction::Pick:
            haveCommit = true;
            break;
        }
    }
    return haveCommit ? PlanProblem::None : PlanProblem::NothingLeft;
}

int resultingCommits(const QList<RebaseStep> &steps)
{
    int count = 0;
    for (const RebaseStep &step : steps) {
        if (step.action == RebaseAction::Pick || step.action == RebaseAction::Reword)
            ++count;
    }
    return count;
}

QString rebaseMessageFile(const QString &folder, int index)
{
    return folder + QStringLiteral("/message-%1.txt").arg(index);
}

RebaseScript buildRebaseScript(const QList<RebaseStep> &steps, const QString &folder)
{
    RebaseScript script;
    // A "group" is one resulting commit: a Pick or Reword plus the Squash/Fixup rows after it.
    QString groupMessage;
    bool groupChanged = false; // the commit needs another message than git would give it
    bool inGroup = false;
    const auto closeGroup = [&] {
        if (inGroup && groupChanged) {
            // "exec" runs a command between two steps; this one replaces the message of the
            // commit just made with the text from a file, without opening an editor.
            script.todo += "exec git commit --amend -q -F "
                           + shellQuoted(rebaseMessageFile(folder, int(script.messages.size()))).toUtf8() + '\n';
            script.messages.append(groupMessage.toUtf8() + '\n');
        }
        inGroup = false;
        groupChanged = false;
    };

    for (const RebaseStep &step : steps) {
        switch (step.action) {
        case RebaseAction::Pick:
        case RebaseAction::Reword:
            closeGroup();
            inGroup = true;
            script.todo += "pick " + step.id.toUtf8() + '\n';
            groupMessage = step.action == RebaseAction::Reword ? step.newMessage.trimmed() : step.message;
            groupChanged = step.action == RebaseAction::Reword && groupMessage != step.message;
            break;
        case RebaseAction::Squash:
            // Joined like a fixup; the combined message is set afterwards by the "exec" line.
            script.todo += "fixup " + step.id.toUtf8() + '\n';
            groupMessage += QStringLiteral("\n\n") + step.message;
            groupChanged = true;
            break;
        case RebaseAction::Fixup:
            script.todo += "fixup " + step.id.toUtf8() + '\n';
            break;
        case RebaseAction::Drop:
            script.todo += "drop " + step.id.toUtf8() + '\n';
            break;
        }
    }
    closeGroup();
    return script;
}

QStringList interactiveRebaseArguments(const QString &firstId, bool isRoot, const QString &todoFile)
{
    // Git calls the "sequence editor" with the name of its instruction file. Ours is a tiny shell
    // function that copies our list over that file, line by line, using only what every shell
    // has built in. "core.editor=true" answers any other editor question with "keep it".
    const QString copy = QStringLiteral("f() { while IFS= read -r l || [ -n \"$l\" ]; do printf '%s\\n' \"$l\"; done < ")
                         + shellQuoted(todoFile) + QStringLiteral(" > \"$1\"; }; f");
    return {QStringLiteral("-c"), QStringLiteral("sequence.editor=") + copy,
            QStringLiteral("-c"), QStringLiteral("core.editor=true"),
            QStringLiteral("rebase"), QStringLiteral("-i"),
            isRoot ? QStringLiteral("--root") : firstId + QStringLiteral("~1")};
}

} // namespace vetka
