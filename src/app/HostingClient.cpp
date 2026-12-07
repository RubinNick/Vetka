#include "HostingClient.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

#include <memory>

namespace vetka {

HostingClient::HostingClient(QObject *parent) : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

QNetworkReply *HostingClient::get(const QUrl &url, const Account &account, const QString &token)
{
    QNetworkRequest request(url);
    hosting::authorize(request, account, token);
    request.setTransferTimeout(20000); // give up after 20 seconds without an answer
    return m_network->get(request);
}

QString HostingClient::describeError(QNetworkReply *reply)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 401 || status == 403)
        return tr("The host did not accept the token (answer %1). Check that it was copied completely, has "
                  "not expired, and may read your account and repositories.")
            .arg(status);
    if (status == 404)
        return tr("The host answered \"not found\" (404). Check the host address.");
    if (status > 0)
        return tr("The host answered with error %1.").arg(status);
    return tr("Could not reach the host: %1").arg(reply->errorString());
}

void HostingClient::verify(const Account &draft, const QString &token,
                           std::function<void(bool, const Account &, const QString &)> callback)
{
    QNetworkReply *reply = get(hosting::userUrl(draft.kind, draft.host), draft, token);
    connect(reply, &QNetworkReply::finished, this, [reply, draft, callback] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            callback(false, draft, describeError(reply));
            return;
        }
        Account account = draft;
        if (!hosting::parseUser(draft.kind, reply->readAll(), &account.username, &account.name)) {
            callback(false, draft, tr("The host's answer was not understood. Check the host type and address."));
            return;
        }
        callback(true, account, QString());
    });
}

void HostingClient::listRepositories(const Account &account, const QString &token,
                                     std::function<void(bool, const QList<RemoteRepo> &, const QString &)> callback)
{
    QNetworkReply *reply = get(hosting::reposUrl(account.kind, account.host), account, token);
    connect(reply, &QNetworkReply::finished, this, [reply, account, callback] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            callback(false, {}, describeError(reply));
            return;
        }
        callback(true, hosting::parseRepos(account.kind, reply->readAll()), QString());
    });
}

// --- Pull requests ---------------------------------------------------------------------------------

QNetworkReply *HostingClient::send(const QByteArray &verb, const QUrl &url, const QByteArray &body,
                                   const Account &account, const QString &token)
{
    QNetworkRequest request(url);
    hosting::authorize(request, account, token);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setTransferTimeout(30000);
    return m_network->sendCustomRequest(request, verb, body);
}

QString HostingClient::describeRefusal(QNetworkReply *reply)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString said = pulls::parseErrorMessage(reply->readAll());
    if (status == 401)
        return describeError(reply);
    if (!said.isEmpty())
        return tr("The host refused (answer %1): %2").arg(status).arg(said);
    return describeError(reply);
}

void HostingClient::listPulls(const Account &account, const QString &token, const RemoteProject &project, bool open,
                              std::function<void(bool, const QList<PullRequest> &, const QString &)> callback)
{
    QNetworkReply *reply = get(pulls::listUrl(account, project, open), account, token);
    connect(reply, &QNetworkReply::finished, this, [reply, callback] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            // GitHub answers 404 for a private project the token may not see.
            callback(false, {},
                     status == 404 ? tr("The host does not show this project to your account (answer 404). Check that "
                                        "the token may read the repository.")
                                   : describeRefusal(reply));
            return;
        }
        callback(true, pulls::parseList(reply->readAll()), QString());
    });
}

void HostingClient::pullChecks(const Account &account, const QString &token, const RemoteProject &project,
                               const QString &commit, std::function<void(bool, const ChecksSummary &)> callback)
{
    QNetworkReply *reply = get(pulls::checksUrl(account, project, commit), account, token);
    connect(reply, &QNetworkReply::finished, this, [reply, callback] {
        reply->deleteLater();
        const bool ok = reply->error() == QNetworkReply::NoError;
        callback(ok, ok ? pulls::parseChecks(reply->readAll()) : ChecksSummary());
    });
}

void HostingClient::pullDetails(const Account &account, const QString &token, const RemoteProject &project,
                                const PullRequest &known,
                                std::function<void(bool, const PullDetails &, const QString &)> callback)
{
    // Four questions go out at once. This small shared record collects the answers; when the
    // last one is in, the callback runs. (shared_ptr: the record lives until nobody uses it.)
    struct Gathering
    {
        PullDetails details;
        int waiting = 4;
        QString error;
    };
    auto state = std::make_shared<Gathering>();
    state->details.pull = known;
    const auto ask = [this, state, callback, account, token](const QUrl &url, bool required,
                                                              std::function<void(const QByteArray &)> read) {
        QNetworkReply *reply = get(url, account, token);
        connect(reply, &QNetworkReply::finished, this, [reply, state, callback, required, read] {
            reply->deleteLater();
            if (reply->error() == QNetworkReply::NoError)
                read(reply->readAll());
            else if (required && state->error.isEmpty())
                state->error = describeRefusal(reply);
            // Checks and reviews may be closed to the token; the rest is still worth showing.
            if (--state->waiting == 0)
                callback(state->error.isEmpty(), state->details, state->error);
        });
    };
    ask(pulls::oneUrl(account, project, known.number), true, [state](const QByteArray &json) {
        const PullRequest pull = pulls::parseOne(json);
        if (pull.valid())
            state->details.pull = pull;
    });
    ask(pulls::commitsUrl(account, project, known.number), false,
        [state](const QByteArray &json) { state->details.commits = pulls::parseCommits(json); });
    ask(pulls::checksUrl(account, project, known.headCommit), false,
        [state](const QByteArray &json) { state->details.checks = pulls::parseChecks(json); });
    ask(pulls::reviewsUrl(account, project, known.number), false,
        [state](const QByteArray &json) { state->details.review = pulls::parseReviews(json); });
}

void HostingClient::createPull(const Account &account, const QString &token, const RemoteProject &project,
                               const NewPullRequest &request,
                               std::function<void(bool, const PullRequest &, const QString &)> callback)
{
    QNetworkReply *reply = send("POST", pulls::createUrl(account, project), pulls::createBody(request), account, token);
    connect(reply, &QNetworkReply::finished, this, [reply, callback] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            callback(false, {}, describeRefusal(reply));
            return;
        }
        const PullRequest pull = pulls::parseOne(reply->readAll());
        callback(pull.valid(), pull, pull.valid() ? QString() : tr("The host's answer was not understood."));
    });
}

void HostingClient::mergePull(const Account &account, const QString &token, const RemoteProject &project, int number,
                              MergeMethod method, std::function<void(bool, const QString &)> callback)
{
    QNetworkReply *reply = send("PUT", pulls::mergeUrl(account, project, number), pulls::mergeBody(method), account, token);
    connect(reply, &QNetworkReply::finished, this, [reply, callback] {
        reply->deleteLater();
        const bool ok = reply->error() == QNetworkReply::NoError;
        callback(ok, ok ? QString() : describeRefusal(reply));
    });
}

// --- Sign-in through the browser ------------------------------------------------------------------

QNetworkReply *HostingClient::postForm(const QUrl &url, const QByteArray &form)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));
    request.setRawHeader("Accept", "application/json"); // otherwise GitHub answers in form style
    request.setRawHeader("User-Agent", "Vetka");
    request.setTransferTimeout(20000);
    return m_network->post(request, form);
}

void HostingClient::requestDeviceCode(const QString &host, const QString &clientId,
                                      std::function<void(const DeviceCode &)> callback)
{
    QNetworkReply *reply = postForm(devicelogin::codeUrl(host), devicelogin::codeBody(clientId));
    connect(reply, &QNetworkReply::finished, this, [reply, callback] {
        reply->deleteLater();
        // A refusal comes with an explanation in the answer, so read it either way.
        DeviceCode code = devicelogin::parseCode(reply->readAll());
        if (!code.valid() && reply->error() != QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 0)
            code.error = tr("Could not reach the host: %1").arg(reply->errorString());
        callback(code);
    });
}

void HostingClient::askDeviceToken(const QString &host, const QString &clientId, const QString &deviceCode,
                                   std::function<void(const DeviceTokenAnswer &)> callback)
{
    QNetworkReply *reply = postForm(devicelogin::tokenUrl(host), devicelogin::tokenBody(clientId, deviceCode));
    connect(reply, &QNetworkReply::finished, this, [reply, callback] {
        reply->deleteLater();
        DeviceTokenAnswer answer = devicelogin::parseToken(reply->readAll());
        if (answer.state == DeviceTokenAnswer::State::Failed && reply->error() != QNetworkReply::NoError
            && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 0) {
            // No connection for a moment is no reason to give up; the next question may get through.
            answer.state = DeviceTokenAnswer::State::Pending;
        }
        callback(answer);
    });
}

} // namespace vetka
