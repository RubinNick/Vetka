#include "HostingClient.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>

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

} // namespace vetka
