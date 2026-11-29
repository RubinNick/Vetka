#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// Git-flow is a way of naming and merging branches: work happens on "feature/..." branches
// that are merged into a development branch; a "release/..." or "hotfix/..." branch is merged
// into the main line and into development, and gets a tag with its version.
// Vetka does this with plain git commands. The settings are kept under the same names the
// separate "git flow" tool uses, so both understand each other.
namespace vetka {

struct FlowSettings
{
    bool configured = false; // false until the repository has been set up for git-flow
    QString mainBranch = QStringLiteral("main");
    QString developBranch = QStringLiteral("develop");
    QString featurePrefix = QStringLiteral("feature/");
    QString releasePrefix = QStringLiteral("release/");
    QString hotfixPrefix = QStringLiteral("hotfix/");
    QString versionTagPrefix; // for example "v", so release 1.2 gets the tag v1.2
};

enum class FlowKind { None, Feature, Release, Hotfix };

// "git config --get-regexp": all git-flow settings of the repository.
QStringList flowSettingsArguments();
FlowSettings parseFlowSettings(const QString &output);

// One git command of a longer procedure, with words for the status line.
struct FlowStep
{
    QStringList args;
    QString what;
    // True for a step that may already have happened in an earlier, interrupted attempt
    // (for example the tag already exists); then its failure is not an error.
    bool mayBeDoneAlready = false;
};

// Stores the settings; creates the development branch from the main one when it is missing.
QList<FlowStep> setupSteps(const FlowSettings &settings, const QStringList &localBranches);

// What kind of git-flow branch "branch" is, and its name without the prefix.
FlowKind flowKind(const FlowSettings &settings, const QString &branch);
QString flowName(const FlowSettings &settings, const QString &branch);
// The prefix for a kind, and the branch new work of that kind starts from.
QString flowPrefix(const FlowSettings &settings, FlowKind kind);
QString flowBase(const FlowSettings &settings, FlowKind kind);

// Creates the branch and switches to it.
QList<FlowStep> startSteps(const FlowSettings &settings, FlowKind kind, const QString &name);

struct FinishOptions
{
    bool deleteBranch = true;
    bool rebaseFirst = false; // features only: replay the feature on top of development first
    bool push = false;        // upload the changed branches (and the tag) afterwards
};

// Merges the branch where it belongs. "branch" is the full name, for example "feature/login".
QList<FlowStep> finishSteps(const FlowSettings &settings, const QString &branch, const FinishOptions &options);

// Why a name cannot be used for a new branch; empty when it is fine.
QString flowNameProblem(const QString &name);

} // namespace vetka
