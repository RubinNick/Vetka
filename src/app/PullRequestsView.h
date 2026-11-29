#pragma once

#include "core/Accounts.h"
#include "core/PullRequests.h"

#include <QHash>
#include <QWidget>

class QLabel;
class QListWidget;
class QPushButton;
class QStackedWidget;
class QToolButton;

namespace vetka {

class HostingClient;
struct PullDetails;

// The "Pull requests" page of a repository: the list from the host on the left, the chosen
// pull request on the right, with buttons to merge it, check it out or open it in the browser.
class PullRequestsView : public QWidget {
    Q_OBJECT
public:
    // Where the pull requests come from. When "problem" is set, the page only shows that text.
    struct Source
    {
        Account account;
        QString token;
        RemoteProject project;
        QString problem;
        bool offerSettings = false; // show a button that opens the settings (to add an account)
    };

    explicit PullRequestsView(QWidget *parent = nullptr);

    void setSource(const Source &source);
    // Asks the host again.
    void reload();
    // After creating a pull request: show the open ones and select it.
    void showCreated(int number);

signals:
    void newRequested();
    void settingsRequested();
    void checkoutRequested(const vetka::PullRequest &pull);
    void showCommitsRequested(const vetka::PullRequest &pull);
    // The host merged a pull request, so the remote branches changed.
    void merged();
    // How many open pull requests there are, for the sidebar.
    void openCountChanged(int count);

private:
    void fillList(const QList<PullRequest> &pulls);
    void selectionChanged();
    void showDetails(const PullDetails &details);
    void clearDetails(const QString &text);
    void mergeSelected();
    const PullRequest *selected() const;
    void setBadge(int number, const QString &text, int tone);

    Source m_source;
    HostingClient *m_client;
    QList<PullRequest> m_pulls;
    QHash<int, PullRequest> m_detailed; // the fuller record of pull requests already opened
    int m_generation = 0; // counts reloads, so late answers of an older list are ignored
    int m_selectAfterLoad = 0;

    QLabel *m_where;
    QToolButton *m_openTab;
    QToolButton *m_closedTab;
    QPushButton *m_new;
    QPushButton *m_refresh;
    QStackedWidget *m_pages; // 0: list and details, 1: a message
    QLabel *m_message;
    QPushButton *m_messageButton;
    QListWidget *m_list;
    QLabel *m_listInfo;

    QWidget *m_details;
    QLabel *m_detailsEmpty;
    QLabel *m_title;
    QLabel *m_sourceChip;
    QLabel *m_targetChip;
    QLabel *m_meta;
    QLabel *m_checks;
    QLabel *m_review;
    QLabel *m_conflicts;
    QLabel *m_body;
    QLabel *m_commitsTitle;
    QLabel *m_commits;
    QPushButton *m_merge;
    QPushButton *m_checkout;
    QPushButton *m_showCommits;
    QPushButton *m_browser;
};

} // namespace vetka
