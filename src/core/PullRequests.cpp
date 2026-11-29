#include "PullRequests.h"

#include <QCoreApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>

namespace vetka {

namespace {

QString tr(const char *text, int n = -1)
{
    return QCoreApplication::translate("PullRequests", text, nullptr, n);
}

QString projectBase(const Account &account, const RemoteProject &project)
{
    return hosting::apiBase(account.kind, account.host).toString() + QStringLiteral("/repos/")
           + QString::fromUtf8(QUrl::toPercentEncoding(project.owner)) + QLatin1Char('/')
           + QString::fromUtf8(QUrl::toPercentEncoding(project.name));
}

PullRequest readPull(const QJsonObject &object)
{
    PullRequest pull;
    pull.number = object.value(QLatin1String("number")).toInt();
    pull.title = object.value(QLatin1String("title")).toString();
    pull.body = object.value(QLatin1String("body")).toString();
    pull.author = object.value(QLatin1String("user")).toObject().value(QLatin1String("login")).toString();
    const QJsonObject head = object.value(QLatin1String("head")).toObject();
    pull.sourceBranch = head.value(QLatin1String("ref")).toString();
    pull.headCommit = head.value(QLatin1String("sha")).toString();
    pull.sourceProject = head.value(QLatin1String("repo")).toObject().value(QLatin1String("full_name")).toString();
    pull.targetBranch = object.value(QLatin1String("base")).toObject().value(QLatin1String("ref")).toString();
    pull.webUrl = object.value(QLatin1String("html_url")).toString();
    pull.created = QDateTime::fromString(object.value(QLatin1String("created_at")).toString(), Qt::ISODate);
    pull.updated = QDateTime::fromString(object.value(QLatin1String("updated_at")).toString(), Qt::ISODate);
    pull.draft = object.value(QLatin1String("draft")).toBool();
    pull.open = object.value(QLatin1String("state")).toString() == QLatin1String("open");
    pull.merged = !object.value(QLatin1String("merged_at")).isNull() && object.contains(QLatin1String("merged_at"));
    if (object.contains(QLatin1String("commits")))
        pull.commitCount = object.value(QLatin1String("commits")).toInt();
    if (object.contains(QLatin1String("changed_files")))
        pull.fileCount = object.value(QLatin1String("changed_files")).toInt();
    // "mergeable" is null while GitHub is still working it out.
    const QJsonValue mergeable = object.value(QLatin1String("mergeable"));
    if (mergeable.isBool())
        pull.conflicts = mergeable.toBool() ? PullRequest::Conflicts::None : PullRequest::Conflicts::Present;
    return pull;
}

} // namespace

QString RemoteProject::label() const
{
    return QUrl(host).host() + QLatin1Char('/') + fullName();
}

RemoteProject parseRemoteUrl(const QString &text)
{
    QString url = text.trimmed();
    RemoteProject project;
    QString host;
    QString path;
    // The short SSH form "git@host:owner/name.git" is not a real URL.
    static const QRegularExpression shortSsh(QStringLiteral("^(?:[^@/]+@)?([^:/]+):(?!/)(.+)$"));
    const QRegularExpressionMatch match = shortSsh.match(url);
    if (!url.contains(QLatin1String("://")) && match.hasMatch()) {
        host = QStringLiteral("https://") + match.captured(1).toLower();
        path = match.captured(2);
    } else {
        const QUrl parsed(url);
        if (!parsed.isValid() || parsed.host().isEmpty())
            return project;
        // The web address of a host is https even when git talks to it over SSH; a port only
        // belongs to the web address when the remote itself is http(s).
        const bool web = parsed.scheme() == QLatin1String("http") || parsed.scheme() == QLatin1String("https");
        host = (web ? parsed.scheme() : QStringLiteral("https")) + QStringLiteral("://") + parsed.host().toLower();
        if (web && parsed.port() > 0)
            host += QLatin1Char(':') + QString::number(parsed.port());
        path = parsed.path();
    }
    while (path.startsWith(QLatin1Char('/')))
        path.remove(0, 1);
    while (path.endsWith(QLatin1Char('/')))
        path.chop(1);
    if (path.endsWith(QLatin1String(".git")))
        path.chop(4);
    const QStringList parts = path.split(QLatin1Char('/'));
    if (parts.size() != 2 || parts.at(0).isEmpty() || parts.at(1).isEmpty())
        return project;
    project.host = host;
    project.owner = parts.at(0);
    project.name = parts.at(1);
    return project;
}

namespace pulls {

bool supported(Account::Kind kind)
{
    return kind == Account::Kind::GitHub;
}

QUrl listUrl(const Account &account, const RemoteProject &project, bool open)
{
    return QUrl(projectBase(account, project)
                + QStringLiteral("/pulls?state=%1&sort=updated&direction=desc&per_page=50")
                      .arg(open ? QStringLiteral("open") : QStringLiteral("closed")));
}

QUrl oneUrl(const Account &account, const RemoteProject &project, int number)
{
    return QUrl(projectBase(account, project) + QStringLiteral("/pulls/%1").arg(number));
}

QUrl commitsUrl(const Account &account, const RemoteProject &project, int number)
{
    return QUrl(projectBase(account, project) + QStringLiteral("/pulls/%1/commits?per_page=100").arg(number));
}

QUrl checksUrl(const Account &account, const RemoteProject &project, const QString &commit)
{
    return QUrl(projectBase(account, project) + QStringLiteral("/commits/%1/check-runs?per_page=100").arg(commit));
}

QUrl reviewsUrl(const Account &account, const RemoteProject &project, int number)
{
    return QUrl(projectBase(account, project) + QStringLiteral("/pulls/%1/reviews?per_page=100").arg(number));
}

QUrl createUrl(const Account &account, const RemoteProject &project)
{
    return QUrl(projectBase(account, project) + QStringLiteral("/pulls"));
}

QUrl mergeUrl(const Account &account, const RemoteProject &project, int number)
{
    return QUrl(projectBase(account, project) + QStringLiteral("/pulls/%1/merge").arg(number));
}

QByteArray createBody(const NewPullRequest &request)
{
    return QJsonDocument(QJsonObject{{QStringLiteral("title"), request.title},
                                     {QStringLiteral("body"), request.body},
                                     {QStringLiteral("head"), request.sourceBranch},
                                     {QStringLiteral("base"), request.targetBranch},
                                     {QStringLiteral("draft"), request.draft}})
        .toJson(QJsonDocument::Compact);
}

QByteArray mergeBody(MergeMethod method)
{
    const QString name = method == MergeMethod::Squash ? QStringLiteral("squash")
                         : method == MergeMethod::Rebase ? QStringLiteral("rebase") : QStringLiteral("merge");
    return QJsonDocument(QJsonObject{{QStringLiteral("merge_method"), name}}).toJson(QJsonDocument::Compact);
}

QList<PullRequest> parseList(const QByteArray &json)
{
    QList<PullRequest> list;
    const QJsonArray array = QJsonDocument::fromJson(json).array();
    for (const QJsonValue &value : array) {
        const PullRequest pull = readPull(value.toObject());
        if (pull.valid())
            list.append(pull);
    }
    return list;
}

PullRequest parseOne(const QByteArray &json)
{
    return readPull(QJsonDocument::fromJson(json).object());
}

QList<PullCommit> parseCommits(const QByteArray &json)
{
    QList<PullCommit> list;
    const QJsonArray array = QJsonDocument::fromJson(json).array();
    for (const QJsonValue &value : array) {
        const QJsonObject object = value.toObject();
        const QJsonObject commit = object.value(QLatin1String("commit")).toObject();
        PullCommit entry;
        entry.id = object.value(QLatin1String("sha")).toString();
        // Only the first line of the message.
        entry.subject = commit.value(QLatin1String("message")).toString().section(QLatin1Char('\n'), 0, 0);
        entry.author = commit.value(QLatin1String("author")).toObject().value(QLatin1String("name")).toString();
        if (!entry.id.isEmpty())
            list.append(entry);
    }
    return list;
}

ChecksSummary parseChecks(const QByteArray &json)
{
    ChecksSummary summary;
    const QJsonArray runs = QJsonDocument::fromJson(json).object().value(QLatin1String("check_runs")).toArray();
    for (const QJsonValue &value : runs) {
        const QJsonObject run = value.toObject();
        ++summary.total;
        if (run.value(QLatin1String("status")).toString() != QLatin1String("completed")) {
            ++summary.running;
            continue;
        }
        const QString conclusion = run.value(QLatin1String("conclusion")).toString();
        // "skipped" and "neutral" do not block anything, so they count as fine.
        if (conclusion == QLatin1String("success") || conclusion == QLatin1String("skipped")
            || conclusion == QLatin1String("neutral"))
            ++summary.passed;
        else
            ++summary.failed;
    }
    return summary;
}

ReviewState parseReviews(const QByteArray &json)
{
    // Reviews come oldest first, so a later verdict of the same person replaces the earlier one.
    QHash<QString, QString> verdicts;
    const QJsonArray array = QJsonDocument::fromJson(json).array();
    for (const QJsonValue &value : array) {
        const QJsonObject review = value.toObject();
        const QString who = review.value(QLatin1String("user")).toObject().value(QLatin1String("login")).toString();
        const QString state = review.value(QLatin1String("state")).toString();
        if (state == QLatin1String("APPROVED") || state == QLatin1String("CHANGES_REQUESTED"))
            verdicts.insert(who, state);
        else if (state == QLatin1String("DISMISSED"))
            verdicts.remove(who);
    }
    ReviewState result = ReviewState::None;
    for (const QString &state : std::as_const(verdicts)) {
        if (state == QLatin1String("CHANGES_REQUESTED"))
            return ReviewState::ChangesRequested;
        result = ReviewState::Approved;
    }
    return result;
}

QString parseErrorMessage(const QByteArray &json)
{
    const QJsonObject object = QJsonDocument::fromJson(json).object();
    QString message = object.value(QLatin1String("message")).toString();
    // GitHub explains "Validation Failed" in a list of errors.
    const QJsonArray errors = object.value(QLatin1String("errors")).toArray();
    for (const QJsonValue &value : errors) {
        const QString detail = value.isString() ? value.toString()
                                                : value.toObject().value(QLatin1String("message")).toString();
        if (!detail.isEmpty())
            message += (message.isEmpty() ? QString() : QStringLiteral(": ")) + detail;
    }
    return message;
}

QString timeAgo(const QDateTime &when, const QDateTime &now)
{
    if (!when.isValid())
        return {};
    const qint64 seconds = when.secsTo(now);
    if (seconds < 60)
        return tr("just now");
    const qint64 minutes = seconds / 60;
    if (minutes < 60)
        return minutes == 1 ? tr("1 minute ago") : tr("%1 minutes ago").arg(minutes);
    const qint64 hours = minutes / 60;
    if (hours < 24)
        return hours == 1 ? tr("1 hour ago") : tr("%1 hours ago").arg(hours);
    const qint64 days = hours / 24;
    if (days == 1)
        return tr("yesterday");
    if (days < 30)
        return tr("%1 days ago").arg(days);
    return QLocale().toString(when.toLocalTime().date(), QLocale::ShortFormat);
}

QString titleFromBranch(const QString &branch)
{
    // Drop the folder part ("feature/"), turn dashes and underscores into spaces.
    QString title = branch.section(QLatin1Char('/'), -1);
    title.replace(QLatin1Char('-'), QLatin1Char(' ')).replace(QLatin1Char('_'), QLatin1Char(' '));
    title = title.simplified();
    if (!title.isEmpty())
        title[0] = title.at(0).toUpper();
    return title;
}

} // namespace pulls

} // namespace vetka
