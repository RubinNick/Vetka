#pragma once

#include "core/Author.h"
#include "core/GitContext.h"
#include "core/GitFlow.h"
#include "core/GitTypes.h"
#include "core/History.h"
#include "core/PullRequests.h"
#include "core/StatusParser.h"

#include <QSet>
#include <QPointer>
#include <QWidget>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QToolButton;
class QTreeView;
class QTreeWidget;
class QTreeWidgetItem;

namespace vetka {

class AccountStore;
class ConflictEditor;
class DiffView;
class FileHistoryView;
class GitOperation;
class HistoryModel;
class PullRequestsView;
struct PullSourceResult; // defined in RepoPage.cpp
class RebasePlanView;
class RepoQueue;

// One repository tab: toolbar, sidebar with branches, the history graph, and below it the
// changed files with their differences.
class RepoPage : public QWidget {
    Q_OBJECT
public:
    RepoPage(const QString &path, AccountStore *accounts, const GitContext &context, QWidget *parent = nullptr);

    QString path() const { return m_path; }
    // Reads status, branches and history again.
    void refresh();
    // New settings for starting git, for example another SSH program.
    void setGitContext(const GitContext &context);

signals:
    void settingsRequested();

protected:
    void showEvent(QShowEvent *event) override;

private:
    enum class Mode { History, FileStatus, Search };

    QWidget *buildToolbar();
    QWidget *buildSidebar();
    void applySidebarFilter();
    void chooseAuthor();
    void saveAuthor(QList<QStringList> commands);
    bool filterSideItem(QTreeWidgetItem *item, const QString &filter, bool parentMatched, int &shown);
    QWidget *buildFilePanels();

    void setMode(Mode mode);
    void onStatus(const GitResult &result);
    void onRefs(const GitResult &refs, const GitResult &remotes, const GitResult &stashes);
    // Asks git for the rows of the history table: all commits, or in Search mode only the
    // commits that match what was typed.
    void loadHistory();
    void onLog(const GitResult &result, bool search);
    // Empties the lower half and shows one line of explanation instead.
    void showNothing(const QString &text);
    void onHistorySelection();
    void showWorkingCopy();
    void showCommit(const Commit &commit);
    void fillWorkingLists();
    void showFileDiff(QListWidget *list);
    void setDiffText(const QString &text);
    // Stages, unstages or throws away one block of the file shown in the diff view.
    void blockAction(int block, int action);
    void showDiffMenu(const QPoint &position);
    void addFileHistoryActions(QMenu *menu, QListWidget *list);
    void checkForOutsideChanges();

    // Runs a git command that changes something, reports failure, then refreshes.
    void runWrite(const QStringList &args, const QString &what, const QByteArray &stdinData = {});
    void stagePaths(const QStringList &paths);
    void unstagePaths(const QStringList &paths);
    // Resolves conflicted files by taking one whole side: the user's own work or the other one.
    void takeConflictSide(bool mine, const QStringList &paths);
    // Opens the side-by-side editor for a file in conflict.
    void openConflictEditor(const QString &path);
    void commit();
    bool canCommit() const;
    void updateCommitButton();
    void push();
    // With a commit id the branch starts at that commit, otherwise at the current one.
    void createBranch(const QString &startCommit = QString());
    void showHistoryMenu(const QPoint &position);
    // Loads the last commit's message when "Amend" is switched on, takes it back when off.
    void amendToggled(bool on);
    void checkout(const QString &branch);
    void sidebarActivated(QTreeWidgetItem *item);
    void sidebarClicked(QTreeWidgetItem *item);
    void openTerminal();
    void discard();
    void stash();
    void merge(const QString &branch = QString());
    void createTag(const QString &commit = QString());
    // Git-flow: reads the setup, shows the window, then runs what was chosen there.
    void openGitFlow();
    // Runs git commands one after another and stops at the first that fails.
    // "then" runs after the last step went well.
    void runFlow(QList<FlowStep> steps, const QString &title, std::function<void()> then = {});
    // Pull requests: the page, the "new" window, and what its buttons do.
    void showPullRequests();
    void newPullRequest();
    void checkoutPullRequest(const PullRequest &pull);
    void showPullRequestCommits(const PullRequest &pull);
    // Finds the project on the host, the account for it and its token, then calls back.
    void findPullSource(std::function<void(const PullSourceResult &)> callback);
    // The sidebar row of the view that is open now.
    QTreeWidgetItem *viewItem() const;
    // Repeats the current branch's own commits on top of a branch or commit, after asking.
    void rebase(const QString &onto);
    // Interactive rebase: first the plan screen for "first" and all commits after it, then git.
    void planInteractiveRebase(const Commit &first);
    void startInteractiveRebase();
    bool rebasing() const { return m_merging && m_pendingCommand == QLatin1String("rebase"); }
    // Makes this repository sign in as the given account; an empty user name clears the choice.
    void useAccount(const QString &host, const QString &username);
    void showSidebarMenu(const QPoint &position);
    // Asks "are you sure" for actions that lose work. Returns true when the user agrees.
    bool confirm(const QString &title, const QString &text, const QString &actionLabel);
    // Asks "are you sure" for ordinary actions that lose nothing. Returns true when the user agrees.
    bool ask(const QString &title, const QString &text, const QString &actionLabel);

    QString m_path;
    AccountStore *m_accounts;
    RepoQueue *m_queue;
    StatusSummary m_status;
    QStringList m_localBranches;
    QStringList m_remotes;
    QStringList m_remoteBranches;
    QString m_mergeMessage; // the text git suggested for the merge commit
    bool m_merging = false; // a merge, cherry-pick, revert or rebase stopped and waits to be finished or aborted
    QString m_pendingCommand = QStringLiteral("merge"); // which of the three: "merge", "cherry-pick", "revert", "rebase"
    QString m_amendMessage; // the last commit's message as loaded for "Amend"
    Mode m_mode = Mode::History;
    bool m_tableHoldsSearch = false; // the history table lists search results, not all commits
    bool m_showingWorkingCopy = false;
    QString m_shownCommit;    // the commit whose files are listed, when not the working copy
    QString m_selectedCommit; // kept across refreshes
    QString m_diffKey;        // which file the diff view shows now
    // What the diff view shows, which decides the buttons on its blocks.
    enum class DiffKind { Other, Unstaged, Staged };
    DiffKind m_diffKind = DiffKind::Other;
    QByteArray m_statusRaw; // git's last status answer, to notice changes made outside Vetka
    bool m_watchBusy = false; // a background status check is running
    QByteArray m_diffRaw; // git's output for the shown file, exactly as printed
    QPointer<GitOperation> m_running;

    QString m_planFirst;     // the oldest commit of the plan on screen
    bool m_planRoot = false; // that commit is the repository's very first one

    HistoryModel *m_model;
    QStackedWidget *m_rightStack; // the normal view, or the interactive rebase plan
    RebasePlanView *m_rebasePlan;
    ConflictEditor *m_conflictEditor;
    QToolButton *m_branchPicker;
    QPushButton *m_commitButton;
    QPushButton *m_pushButton;
    QPushButton *m_pullButton;
    QToolButton *m_mergeButton;
    QToolButton *m_stashButton;
    QToolButton *m_discardButton;
    QTreeWidget *m_sidebar;
    QLineEdit *m_sideFilter = nullptr;
    FileHistoryView *m_fileHistory = nullptr; // history and blame of one file
    PullRequestsView *m_pulls = nullptr;      // the pull requests of the project on the host
    QTreeWidgetItem *m_pullsItem = nullptr;
    int m_openPulls = -1; // how many open pull requests; -1 while unknown
    QString m_pullProject; // "owner/name" of the project the page shows
    QWidget *m_branchBar = nullptr;      // "Show [branch]" above the history graph
    QComboBox *m_historyBranch = nullptr; // which branch the graph shows; data is the ref name
    QToolButton *m_authorButton = nullptr;
    AuthorSettings m_authorSettings; // commit author: default and this repository's own
    QSet<QString> m_collapsedSections; // headings the user folded, by title
    QTreeWidgetItem *m_fileStatusItem = nullptr;
    QTreeWidgetItem *m_historyItem = nullptr;
    QTreeWidgetItem *m_searchItem = nullptr;
    QWidget *m_historyPanel; // the search bar and the history table together
    QWidget *m_searchBar;
    QComboBox *m_searchField;
    QLineEdit *m_searchText;
    QLabel *m_searchInfo;
    QTreeView *m_history;
    int m_historyLimit;      // how many commits the history asks git for
    QWidget *m_moreBar;      // "showing the newest N commits" with a button to load more
    QLabel *m_moreText;
    QLabel *m_firstTitle;
    QPushButton *m_firstButton;
    QListWidget *m_firstList; // staged files, or the files of the selected commit
    QWidget *m_secondHeader;
    QLabel *m_secondTitle;
    QListWidget *m_secondList; // unstaged files
    QLabel *m_diffTitle;
    DiffView *m_diff;
    QWidget *m_commitBox;
    QPlainTextEdit *m_message;
    QPushButton *m_commitNow;
    QCheckBox *m_amend;
    QLabel *m_statusText;
    QToolButton *m_cancel;
};

} // namespace vetka
