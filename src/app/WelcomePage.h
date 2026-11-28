#pragma once

#include "core/GitContext.h"
#include "core/GitTypes.h"

#include <QHash>
#include <QWidget>

class QComboBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QLineEdit;
class QListView;
class QSortFilterProxyModel;
class QStandardItem;
class QStandardItemModel;

namespace vetka {

class AccountStore;
class HostingClient;
class RepoQueue;
class RepoRegistry;

// The "New tab" page: a searchable list of the repositories Vetka knows, each with its current
// branch and the number of files waiting to be committed.
class WelcomePage : public QWidget {
    Q_OBJECT
public:
    WelcomePage(RepoRegistry *registry, AccountStore *accounts, const GitContext &context,
                const QString &gitDescription,
                QWidget *parent = nullptr);

    // Reads branch and change counts again for every repository in the list.
    void refreshStatuses();
    void setGitContext(const GitContext &context);

signals:
    void openRepositoryRequested(const QString &folder);
    // The user wants to pick a folder to open.
    void browseRequested();
    // The user wants to add or remove accounts.
    void accountsRequested();

protected:
    void showEvent(QShowEvent *event) override;

private:
    void rebuild();
    void requestStatus(const QString &path);
    void applyStatus(const QString &path, const GitResult &result);
    void scanFolder();
    void cloneRepository();
    void createRepository();
    void fillAccountPicker();
    void loadRemoteRepositories();
    void cloneRemote(QListWidgetItem *item);
    void showContextMenu(const QPoint &position);
    void openIndex(const QModelIndex &index);
    void updateEmptyState();

    GitContext m_context;
    RepoRegistry *m_registry;
    AccountStore *m_accounts;
    HostingClient *m_hosting;
    QComboBox *m_accountPicker;
    QLineEdit *m_remoteSearch;
    QListWidget *m_remoteList;
    QLabel *m_remoteMessage;
    RepoQueue *m_queue;
    QStandardItemModel *m_model;
    QSortFilterProxyModel *m_proxy;
    QLineEdit *m_search;
    QListView *m_list;
    QLabel *m_empty;
    QLabel *m_message;
    QHash<QString, QStandardItem *> m_items; // by repository path
    bool m_hasGit;
};

} // namespace vetka
