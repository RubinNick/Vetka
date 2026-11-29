#pragma once

#include "Accounts.h"

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>
#include <QUrl>

// Pull requests: asking the people of a project to merge one branch into another, on the
// website of the hosting service. Here is everything that needs no network and no window:
// the addresses to ask and how to read the answers. Only GitHub is supported so far.
namespace vetka {

// The project a repository is uploaded to, taken from the address of its remote.
struct RemoteProject
{
    QString host;  // "https://github.com"
    QString owner; // "RubinNick"
    QString name;  // "Vetka"

    bool valid() const { return !host.isEmpty() && !owner.isEmpty() && !name.isEmpty(); }
    QString fullName() const { return owner + QLatin1Char('/') + name; }
    // "github.com/RubinNick/Vetka"
    QString label() const;
};

// Understands https://host/owner/name(.git), git@host:owner/name.git and ssh://git@host/owner/name.
RemoteProject parseRemoteUrl(const QString &url);

struct PullRequest
{
    int number = 0;
    QString title;
    QString body;
    QString author;
    QString sourceBranch;
    QString targetBranch;
    QString sourceProject; // "owner/name" of the project the source branch lives in
    QString headCommit;
    QString webUrl;
    QDateTime created;
    QDateTime updated;
    bool draft = false;
    bool open = true;
    bool merged = false;
    // Only known after asking for the single pull request:
    int commitCount = -1;
    int fileCount = -1;
    enum class Conflicts { Unknown, None, Present };
    Conflicts conflicts = Conflicts::Unknown;

    bool valid() const { return number > 0; }
};

struct PullCommit
{
    QString id;
    QString subject;
    QString author;
};

// The automatic checks (builds, tests) of the newest commit of a pull request.
struct ChecksSummary
{
    int total = 0;
    int passed = 0;
    int failed = 0;
    int running = 0;
};

enum class ReviewState { None, Approved, ChangesRequested };

enum class MergeMethod { MergeCommit, Squash, Rebase };

struct NewPullRequest
{
    QString title;
    QString body;
    QString sourceBranch;
    QString targetBranch;
    bool draft = false;
};

namespace pulls {

bool supported(Account::Kind kind);

QUrl listUrl(const Account &account, const RemoteProject &project, bool open);
QUrl oneUrl(const Account &account, const RemoteProject &project, int number);
QUrl commitsUrl(const Account &account, const RemoteProject &project, int number);
QUrl checksUrl(const Account &account, const RemoteProject &project, const QString &commit);
QUrl reviewsUrl(const Account &account, const RemoteProject &project, int number);
QUrl createUrl(const Account &account, const RemoteProject &project);
QUrl mergeUrl(const Account &account, const RemoteProject &project, int number);

// What to send with createUrl() (POST) and mergeUrl() (PUT).
QByteArray createBody(const NewPullRequest &request);
QByteArray mergeBody(MergeMethod method);

QList<PullRequest> parseList(const QByteArray &json);
PullRequest parseOne(const QByteArray &json);
QList<PullCommit> parseCommits(const QByteArray &json);
ChecksSummary parseChecks(const QByteArray &json);
// The newest verdict of each reviewer counts; one "changes requested" outweighs approvals.
ReviewState parseReviews(const QByteArray &json);
// The sentence a host puts into the answer of a refused request; empty when there is none.
QString parseErrorMessage(const QByteArray &json);

// "5 minutes ago", "yesterday", "3 days ago", or the date when it is long ago.
QString timeAgo(const QDateTime &when, const QDateTime &now);
// A title made from a branch name: "feature/login-page" becomes "Login page".
QString titleFromBranch(const QString &branch);

} // namespace pulls

} // namespace vetka
