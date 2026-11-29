#include "GitFlow.h"

#include <QCoreApplication>

namespace vetka {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("GitFlow", text);
}

FlowStep step(const QStringList &args, const QString &what, bool mayBeDoneAlready = false)
{
    return FlowStep{args, what, mayBeDoneAlready};
}

// A merge that always makes a merge commit (--no-ff), so the history shows where the branch
// was, and that never opens an editor for the message (--no-edit).
QStringList mergeArguments(const QString &branch)
{
    return {QStringLiteral("merge"), QStringLiteral("--no-ff"), QStringLiteral("--no-edit"), branch};
}

} // namespace

QStringList flowSettingsArguments()
{
    return {QStringLiteral("config"), QStringLiteral("--get-regexp"), QStringLiteral("^gitflow\\.")};
}

FlowSettings parseFlowSettings(const QString &output)
{
    FlowSettings settings;
    bool main = false;
    bool develop = false;
    for (const QString &line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        // "<key> <value>"; the value may be empty (a version tag prefix of nothing).
        const int space = line.indexOf(QLatin1Char(' '));
        const QString key = (space < 0 ? line : line.left(space)).toLower();
        const QString value = space < 0 ? QString() : line.mid(space + 1).trimmed();
        if (key == QLatin1String("gitflow.branch.master")) {
            settings.mainBranch = value;
            main = !value.isEmpty();
        } else if (key == QLatin1String("gitflow.branch.develop")) {
            settings.developBranch = value;
            develop = !value.isEmpty();
        } else if (key == QLatin1String("gitflow.prefix.feature")) {
            settings.featurePrefix = value;
        } else if (key == QLatin1String("gitflow.prefix.release")) {
            settings.releasePrefix = value;
        } else if (key == QLatin1String("gitflow.prefix.hotfix")) {
            settings.hotfixPrefix = value;
        } else if (key == QLatin1String("gitflow.prefix.versiontag")) {
            settings.versionTagPrefix = value;
        }
    }
    settings.configured = main && develop;
    return settings;
}

QList<FlowStep> setupSteps(const FlowSettings &settings, const QStringList &localBranches)
{
    const auto set = [](const QString &key, const QString &value) {
        return step({QStringLiteral("config"), QStringLiteral("--local"), key, value}, tr("Saving the git-flow setup"));
    };
    QList<FlowStep> steps = {
        set(QStringLiteral("gitflow.branch.master"), settings.mainBranch),
        set(QStringLiteral("gitflow.branch.develop"), settings.developBranch),
        set(QStringLiteral("gitflow.prefix.feature"), settings.featurePrefix),
        set(QStringLiteral("gitflow.prefix.release"), settings.releasePrefix),
        set(QStringLiteral("gitflow.prefix.hotfix"), settings.hotfixPrefix),
        set(QStringLiteral("gitflow.prefix.versiontag"), settings.versionTagPrefix),
    };
    if (!localBranches.contains(settings.developBranch) && localBranches.contains(settings.mainBranch)) {
        steps << step({QStringLiteral("branch"), settings.developBranch, settings.mainBranch},
                      tr("Creating %1 from %2").arg(settings.developBranch, settings.mainBranch));
    }
    return steps;
}

QString flowPrefix(const FlowSettings &settings, FlowKind kind)
{
    switch (kind) {
    case FlowKind::Feature:
        return settings.featurePrefix;
    case FlowKind::Release:
        return settings.releasePrefix;
    case FlowKind::Hotfix:
        return settings.hotfixPrefix;
    case FlowKind::None:
        break;
    }
    return {};
}

QString flowBase(const FlowSettings &settings, FlowKind kind)
{
    // A hotfix repairs what is released, so it starts from the main line.
    return kind == FlowKind::Hotfix ? settings.mainBranch : settings.developBranch;
}

FlowKind flowKind(const FlowSettings &settings, const QString &branch)
{
    for (const FlowKind kind : {FlowKind::Feature, FlowKind::Release, FlowKind::Hotfix}) {
        const QString prefix = flowPrefix(settings, kind);
        if (!prefix.isEmpty() && branch.startsWith(prefix) && branch.size() > prefix.size())
            return kind;
    }
    return FlowKind::None;
}

QString flowName(const FlowSettings &settings, const QString &branch)
{
    return branch.mid(flowPrefix(settings, flowKind(settings, branch)).size());
}

QList<FlowStep> startSteps(const FlowSettings &settings, FlowKind kind, const QString &name)
{
    const QString branch = flowPrefix(settings, kind) + name;
    const QString base = flowBase(settings, kind);
    return {step({QStringLiteral("switch"), QStringLiteral("-c"), branch, base},
                 tr("Creating %1 from %2").arg(branch, base))};
}

QList<FlowStep> finishSteps(const FlowSettings &settings, const QString &branch, const FinishOptions &options)
{
    const FlowKind kind = flowKind(settings, branch);
    if (kind == FlowKind::None)
        return {};
    const QString main = settings.mainBranch;
    const QString develop = settings.developBranch;
    const auto switchTo = [](const QString &target) {
        return step({QStringLiteral("switch"), target}, tr("Switching to %1").arg(target));
    };
    const auto merge = [&](const QString &into) {
        // Merging what is already merged just answers "Already up to date".
        return step(mergeArguments(branch), tr("Merging %1 into %2").arg(branch, into));
    };

    QList<FlowStep> steps;
    QStringList toPush;
    if (kind == FlowKind::Feature) {
        if (options.rebaseFirst)
            // "rebase <onto> <branch>" switches to the branch first, wherever we are now.
            steps << step({QStringLiteral("rebase"), develop, branch}, tr("Rebasing %1 onto %2").arg(branch, develop));
        steps << switchTo(develop) << merge(develop);
        toPush << develop;
    } else {
        const QString tag = settings.versionTagPrefix + flowName(settings, branch);
        steps << switchTo(main) << merge(main);
        steps << step({QStringLiteral("tag"), QStringLiteral("-a"), tag, QStringLiteral("-m"),
                       tr("Version %1").arg(flowName(settings, branch))},
                      tr("Adding the tag %1").arg(tag), true);
        steps << switchTo(develop) << merge(develop);
        toPush << main << develop << QStringLiteral("refs/tags/") + tag;
    }
    if (options.deleteBranch) {
        // -d (small d) refuses to delete a branch that is not fully merged: a safety net.
        steps << step({QStringLiteral("branch"), QStringLiteral("-d"), branch}, tr("Deleting %1").arg(branch));
    }
    if (options.push) {
        steps << step(QStringList{QStringLiteral("push"), QStringLiteral("--progress"), QStringLiteral("origin")} + toPush,
                      tr("Pushing"));
    }
    return steps;
}

QString flowNameProblem(const QString &name)
{
    if (name.trimmed().isEmpty())
        return tr("Type a name.");
    // The characters git does not allow in branch names, in simple words.
    static const QString forbidden = QStringLiteral(" ~^:?*[\\");
    for (const QChar c : name) {
        if (forbidden.contains(c) || c.unicode() < 0x20)
            return tr("A name cannot contain spaces or any of ~ ^ : ? * [ \\");
    }
    if (name.startsWith(QLatin1Char('/')) || name.endsWith(QLatin1Char('/')) || name.endsWith(QLatin1Char('.'))
        || name.contains(QLatin1String("..")) || name.contains(QLatin1String("//")) || name.endsWith(QLatin1String(".lock"))
        || name.startsWith(QLatin1Char('-')) || name.contains(QLatin1String("@{")))
        return tr("Git does not accept this name.");
    return {};
}

} // namespace vetka
