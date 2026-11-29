#include "core/PullRequests.h"

#include <QtTest>

using namespace vetka;

namespace {

// The samples below are JSON written with ' instead of ", to keep them readable in C++.
QByteArray js(const char *text)
{
    return QByteArray(text).replace('\'', '"');
}

} // namespace

class PullRequestsTest : public QObject {
    Q_OBJECT

private slots:
    void readsRemoteAddresses_data()
    {
        QTest::addColumn<QString>("url");
        QTest::addColumn<QString>("host");
        QTest::addColumn<QString>("full");
        QTest::newRow("https") << "https://github.com/RubinNick/Vetka.git" << "https://github.com" << "RubinNick/Vetka";
        QTest::newRow("https plain") << "https://GitHub.com/RubinNick/Vetka/" << "https://github.com" << "RubinNick/Vetka";
        QTest::newRow("user in url") << "https://alice@github.com/a/b.git" << "https://github.com" << "a/b";
        QTest::newRow("short ssh") << "git@github.com:RubinNick/Vetka.git" << "https://github.com" << "RubinNick/Vetka";
        QTest::newRow("ssh url") << "ssh://git@github.com:22/a/b.git" << "https://github.com" << "a/b";
        QTest::newRow("own server") << "http://127.0.0.1:8765/a/b.git" << "http://127.0.0.1:8765" << "a/b";
        QTest::newRow("folder") << "/home/me/repo.git" << "" << "/";
        QTest::newRow("windows folder") << "C:/work/repo.git" << "" << "/";
        QTest::newRow("too deep") << "https://gitlab.com/group/sub/project.git" << "" << "/";
    }

    void readsRemoteAddresses()
    {
        QFETCH(QString, url);
        QFETCH(QString, host);
        QFETCH(QString, full);
        const RemoteProject project = parseRemoteUrl(url);
        QCOMPARE(project.host, host);
        QCOMPARE(project.fullName(), full);
        QCOMPARE(project.valid(), !host.isEmpty());
    }

    void buildsAddresses()
    {
        Account account;
        account.host = QStringLiteral("https://github.com");
        const RemoteProject project = parseRemoteUrl(QStringLiteral("git@github.com:RubinNick/Vetka.git"));
        QCOMPARE(project.label(), QStringLiteral("github.com/RubinNick/Vetka"));
        QCOMPARE(pulls::listUrl(account, project, true).toString(),
                 QStringLiteral("https://api.github.com/repos/RubinNick/Vetka/pulls?state=open&sort=updated&direction=desc&per_page=50"));
        QCOMPARE(pulls::mergeUrl(account, project, 15).toString(),
                 QStringLiteral("https://api.github.com/repos/RubinNick/Vetka/pulls/15/merge"));
        account.host = QStringLiteral("https://git.example.com");
        QCOMPARE(pulls::createUrl(account, project).toString(),
                 QStringLiteral("https://git.example.com/api/v3/repos/RubinNick/Vetka/pulls"));
        QVERIFY(pulls::supported(Account::Kind::GitHub));
        QVERIFY(!pulls::supported(Account::Kind::GitLab));
    }

    void readsList()
    {
        const QByteArray json = js("[ "
            "{'number': 15, 'title': 'File history and blame', 'body': 'Text', 'state': 'open', 'draft': false, "
            "'html_url': 'https://github.com/RubinNick/Vetka/pull/15', 'user': {'login': 'RubinNick'}, "
            "'created_at': '2026-11-29T08:00:00Z', 'updated_at': '2026-11-29T09:00:00Z', 'merged_at': null, "
            "'head': {'ref': 'm4_milestone', 'sha': 'd045619', 'repo': {'full_name': 'RubinNick/Vetka'}}, "
            "'base': {'ref': 'develop'}}, "
            "{'number': 12, 'title': 'Translate', 'body': null, 'state': 'closed', 'draft': true, "
            "'user': {'login': 'alexkim'}, 'merged_at': '2026-11-20T10:00:00Z', "
            "'head': {'ref': 'i18n', 'sha': 'abc', 'repo': null}, 'base': {'ref': 'develop'}}, "
            "{'title': 'no number'} "
            "] ");
        const QList<PullRequest> list = pulls::parseList(json);
        QCOMPARE(list.size(), 2);
        QCOMPARE(list.at(0).number, 15);
        QCOMPARE(list.at(0).sourceBranch, QStringLiteral("m4_milestone"));
        QCOMPARE(list.at(0).targetBranch, QStringLiteral("develop"));
        QCOMPARE(list.at(0).sourceProject, QStringLiteral("RubinNick/Vetka"));
        QCOMPARE(list.at(0).author, QStringLiteral("RubinNick"));
        QVERIFY(list.at(0).open);
        QVERIFY(!list.at(0).merged);
        QCOMPARE(list.at(0).updated.toUTC().time().hour(), 9);
        QCOMPARE(list.at(0).commitCount, -1);
        QVERIFY(list.at(1).draft);
        QVERIFY(!list.at(1).open);
        QVERIFY(list.at(1).merged);
        QVERIFY(list.at(1).sourceProject.isEmpty()); // the fork was deleted
    }

    void readsDetails()
    {
        PullRequest pull = pulls::parseOne(js("{'number': 15, 'title': 'T', 'state': 'open', 'commits': 3, "
            "'changed_files': 12, 'mergeable': true, 'head': {'ref': 'a', 'sha': 's'}, 'base': {'ref': 'b'}} "));
        QCOMPARE(pull.commitCount, 3);
        QCOMPARE(pull.fileCount, 12);
        QCOMPARE(pull.conflicts, PullRequest::Conflicts::None);
        pull = pulls::parseOne(js("{'number': 15, 'mergeable': false} "));
        QCOMPARE(pull.conflicts, PullRequest::Conflicts::Present);
        pull = pulls::parseOne(js("{'number': 15, 'mergeable': null} "));
        QCOMPARE(pull.conflicts, PullRequest::Conflicts::Unknown);
        QVERIFY(!pulls::parseOne("not json").valid());

        const QList<PullCommit> commits = pulls::parseCommits(js("[ "
            "{'sha': 'd045619aa', 'commit': {'message': 'file history\\n\\nlong text', 'author': {'name': 'Nick'}}}, "
            "{'sha': '4ff7757bb', 'commit': {'message': 'blame', 'author': {'name': 'Nick'}}}] "));
        QCOMPARE(commits.size(), 2);
        QCOMPARE(commits.at(0).subject, QStringLiteral("file history"));
        QCOMPARE(commits.at(1).author, QStringLiteral("Nick"));
    }

    void countsChecksAndReviews()
    {
        const ChecksSummary checks = pulls::parseChecks(js("{'total_count': 5, 'check_runs': [ "
            "{'status': 'completed', 'conclusion': 'success'}, "
            "{'status': 'completed', 'conclusion': 'skipped'}, "
            "{'status': 'completed', 'conclusion': 'failure'}, "
            "{'status': 'in_progress', 'conclusion': null}, "
            "{'status': 'queued', 'conclusion': null}]} "));
        QCOMPARE(checks.total, 5);
        QCOMPARE(checks.passed, 2);
        QCOMPARE(checks.failed, 1);
        QCOMPARE(checks.running, 2);
        QCOMPARE(pulls::parseChecks("{}").total, 0);

        QCOMPARE(pulls::parseReviews("[]"), ReviewState::None);
        QCOMPARE(pulls::parseReviews(js("[{'user': {'login': 'a'}, 'state': 'COMMENTED'}] ")), ReviewState::None);
        QCOMPARE(pulls::parseReviews(js("[{'user': {'login': 'a'}, 'state': 'APPROVED'}] ")), ReviewState::Approved);
        // b asked for changes and approved later; a approved.
        QCOMPARE(pulls::parseReviews(js("[{'user': {'login': 'b'}, 'state': 'CHANGES_REQUESTED'}, "
            "{'user': {'login': 'a'}, 'state': 'APPROVED'}, "
            "{'user': {'login': 'b'}, 'state': 'APPROVED'}] ")),
                 ReviewState::Approved);
        QCOMPARE(pulls::parseReviews(js("[{'user': {'login': 'a'}, 'state': 'APPROVED'}, "
            "{'user': {'login': 'b'}, 'state': 'CHANGES_REQUESTED'}] ")),
                 ReviewState::ChangesRequested);
    }

    void writesRequests()
    {
        NewPullRequest request;
        request.title = QStringLiteral("Title \"quoted\"");
        request.body = QStringLiteral("line 1\nline 2");
        request.sourceBranch = QStringLiteral("feature/x");
        request.targetBranch = QStringLiteral("develop");
        request.draft = true;
        const QJsonObject sent = QJsonDocument::fromJson(pulls::createBody(request)).object();
        QCOMPARE(sent.value(QLatin1String("title")).toString(), request.title);
        QCOMPARE(sent.value(QLatin1String("head")).toString(), QStringLiteral("feature/x"));
        QCOMPARE(sent.value(QLatin1String("base")).toString(), QStringLiteral("develop"));
        QCOMPARE(sent.value(QLatin1String("draft")).toBool(), true);
        QCOMPARE(pulls::mergeBody(MergeMethod::Squash), QByteArray(js("{'merge_method':'squash'}")));

        QCOMPARE(pulls::parseErrorMessage(js("{'message': 'Validation Failed', 'errors': [ "
            "{'message': 'A pull request already exists for RubinNick:m4.'}]} ")),
                 QStringLiteral("Validation Failed: A pull request already exists for RubinNick:m4."));
        QVERIFY(pulls::parseErrorMessage("<html>").isEmpty());
    }

    void describesTimeAndTitles()
    {
        const QDateTime now = QDateTime::fromString(QStringLiteral("2026-11-29T12:00:00Z"), Qt::ISODate);
        QCOMPARE(pulls::timeAgo(now.addSecs(-20), now), QStringLiteral("just now"));
        QCOMPARE(pulls::timeAgo(now.addSecs(-60), now), QStringLiteral("1 minute ago"));
        QCOMPARE(pulls::timeAgo(now.addSecs(-2 * 3600 - 5), now), QStringLiteral("2 hours ago"));
        QCOMPARE(pulls::timeAgo(now.addDays(-1), now), QStringLiteral("yesterday"));
        QCOMPARE(pulls::timeAgo(now.addDays(-3), now), QStringLiteral("3 days ago"));
        QVERIFY(pulls::timeAgo(QDateTime(), now).isEmpty());
        QCOMPARE(pulls::titleFromBranch(QStringLiteral("feature/login-page")), QStringLiteral("Login page"));
        QCOMPARE(pulls::titleFromBranch(QStringLiteral("m4_milestone")), QStringLiteral("M4 milestone"));
    }
};

QTEST_GUILESS_MAIN(PullRequestsTest)
#include "tst_pullrequests.moc"
