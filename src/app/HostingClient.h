#pragma once

#include "core/Accounts.h"

#include <QObject>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace vetka {

// Talks to the web API of GitHub, GitLab or Bitbucket. Answers arrive later through the
// callback (in C# terms: like an async method that calls you back on the UI thread).
class HostingClient : public QObject {
    Q_OBJECT
public:
    explicit HostingClient(QObject *parent = nullptr);

    // Asks the host who the token belongs to. On success "account" has username and name filled.
    void verify(const Account &draft, const QString &token,
                std::function<void(bool ok, const Account &account, const QString &error)> callback);
    // The repositories the account can reach, most recently used first (up to 100).
    void listRepositories(const Account &account, const QString &token,
                          std::function<void(bool ok, const QList<RemoteRepo> &repos, const QString &error)> callback);

private:
    QNetworkReply *get(const QUrl &url, const Account &account, const QString &token);
    static QString describeError(QNetworkReply *reply);

    QNetworkAccessManager *m_network;
};

} // namespace vetka
