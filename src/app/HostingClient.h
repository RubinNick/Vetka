#pragma once

#include "core/Accounts.h"
#include "core/DeviceLogin.h"
#include "core/PullRequests.h"

#include <QObject>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;

namespace vetka {

// Talks to the web API of GitHub, GitLab or Bitbucket. Answers arrive later through the
// callback (in C# terms: like an async method that calls you back on the UI thread).
// Everything shown about one pull request, gathered from several questions to the host.
struct PullDetails
{
    PullRequest pull;
    QList<PullCommit> commits;
    ChecksSummary checks;
    ReviewState review = ReviewState::None;
};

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

    // --- Pull requests (GitHub) ----------------------------------------------------------------
    void listPulls(const Account &account, const QString &token, const RemoteProject &project, bool open,
                   std::function<void(bool ok, const QList<PullRequest> &pulls, const QString &error)> callback);
    // Only the checks of one commit; used for the small badges in the list.
    void pullChecks(const Account &account, const QString &token, const RemoteProject &project, const QString &commit,
                    std::function<void(bool ok, const ChecksSummary &checks)> callback);
    // Details, commits, checks and reviews; "known" is the entry from the list.
    void pullDetails(const Account &account, const QString &token, const RemoteProject &project,
                     const PullRequest &known,
                     std::function<void(bool ok, const PullDetails &details, const QString &error)> callback);
    void createPull(const Account &account, const QString &token, const RemoteProject &project,
                    const NewPullRequest &request,
                    std::function<void(bool ok, const PullRequest &pull, const QString &error)> callback);
    void mergePull(const Account &account, const QString &token, const RemoteProject &project, int number,
                   MergeMethod method, std::function<void(bool ok, const QString &error)> callback);

    // --- Sign-in through the browser (GitHub device flow) ---------------------------------------
    // Step 1: asks for the code the user types in the browser.
    void requestDeviceCode(const QString &host, const QString &clientId,
                           std::function<void(const DeviceCode &code)> callback);
    // Step 3, repeated: asks whether the user approved.
    void askDeviceToken(const QString &host, const QString &clientId, const QString &deviceCode,
                        std::function<void(const DeviceTokenAnswer &answer)> callback);

private:
    QNetworkReply *postForm(const QUrl &url, const QByteArray &form);
    // Sends data: "verb" is POST or PUT.
    QNetworkReply *send(const QByteArray &verb, const QUrl &url, const QByteArray &body, const Account &account,
                        const QString &token);
    // Like describeError, but prefers the sentence the host wrote into its answer.
    static QString describeRefusal(QNetworkReply *reply);
    QNetworkReply *get(const QUrl &url, const Account &account, const QString &token);
    static QString describeError(QNetworkReply *reply);

    QNetworkAccessManager *m_network;
};

} // namespace vetka
