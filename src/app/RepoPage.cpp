#include "RepoPage.h"

#include "AuthorDialog.h"
#include "ConflictEditor.h"
#include "DiffView.h"
#include "FileHistoryView.h"
#include "GitFlowDialog.h"
#include "HostingClient.h"
#include "NewPullRequestDialog.h"
#include "PullRequestsView.h"
#include "HistoryView.h"
#include "RebasePlanView.h"
#include "Shortcuts.h"
#include "Theme.h"

#include "core/Accounts.h"
#include "core/GitOperation.h"
#include "core/Patch.h"
#include "core/RebasePlan.h"
#include "core/RepoQueue.h"

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QFrame>
#include <QApplication>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QFileInfo>
#include <QMessageBox>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QShowEvent>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyledItemDelegate>
#include <QTextBlock>
#include <QTimer>
#include <QToolButton>
#include <QTreeView>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

#include <memory>

namespace vetka {

namespace {

constexpr int HistoryLimit = 2000;
constexpr int SearchLimit = 500; // a search shows at most this many commits
constexpr int DiffLineLimit = 5000;

// Data kept on sidebar rows and file rows.
enum Role {
    KindRole = Qt::UserRole + 1, // sidebar: what the row is
    NameRole,                    // sidebar: branch, tag or remote name; file lists: the path
    TitleRole,                   // sidebar heading: its plain title, without arrow and count
    CurrentRole,                 // sidebar: true on the branch that is checked out
    LetterRole,                  // file lists: git's status letter
    CommitRole,                  // sidebar: full ref name to find in the history
};
enum SideKind { SideHeader, SideFileStatus, SideHistory, SideSearch, SideBranch, SideTag, SideRemote, SideRemoteBranch, SideStash, SideFolder, SidePullRequests };

QColor letterColor(QChar letter)
{
    const bool dark = Theme::isDark();
    switch (letter.unicode()) {
    case 'A': return dark ? QColor(0x7f, 0xe0, 0xb0) : QColor(0x17, 0x7a, 0x4f);
    case 'D': return dark ? QColor(0xff, 0x8f, 0x8f) : QColor(0xb4, 0x23, 0x23);
    case '?': return dark ? QColor(0xb7, 0xa8, 0xff) : QColor(0x5b, 0x45, 0xc4);
    case 'U': return dark ? QColor(0xff, 0x8f, 0x8f) : QColor(0xb4, 0x23, 0x23);
    default: return dark ? QColor(0xff, 0xcf, 0x80) : QColor(0x8a, 0x5a, 0x00);
    }
}

// A file row: the status letter in its colour, then the path.
// The sidebar tree. It marks the checked-out branch with a dot at the very left edge, at the
// same place however deep the row is indented, so the eye finds it at once.
class SideTree : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget; // take over the constructors of QTreeWidget

protected:
    // Qt calls this for every visible row; "override" replaces the inherited behaviour.
    void drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QTreeWidget::drawRow(painter, option, index);
        if (!index.data(CurrentRole).toBool())
            return;
        const bool selected = selectionModel()->isSelected(index);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(selected ? QColor(Qt::white) : Theme::accent());
        painter->drawEllipse(QPointF(11, option.rect.center().y() + 0.5), 3.5, 3.5);
        painter->restore();
    }
};

class FileDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(qMax(size.height(), 26));
        return size;
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        const QString path = opt.text;
        opt.text.clear();
        opt.widget->style()->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, opt.widget);

        const QChar letter = index.data(LetterRole).toChar();
        painter->save();
        QFont bold = opt.font;
        bold.setBold(true);
        painter->setFont(bold);
        painter->setPen(letterColor(letter));
        const QRect letterRect(opt.rect.left() + 10, opt.rect.top(), 16, opt.rect.height());
        painter->drawText(letterRect, Qt::AlignVCenter | Qt::AlignLeft, QString(letter));

        painter->setFont(opt.font);
        painter->setPen(opt.palette.color(opt.state & QStyle::State_Selected ? QPalette::HighlightedText
                                                                              : QPalette::Text));
        const QRect textRect = opt.rect.adjusted(30, 0, -6, 0);
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                          opt.fontMetrics.elidedText(path, Qt::ElideMiddle, textRect.width()));
        painter->restore();
    }
};

QFrame *divider(QWidget *parent)
{
    auto *line = new QFrame(parent);
    line->setObjectName(QStringLiteral("Divider"));
    line->setFixedSize(1, 22);
    return line;
}

// "git diff" for one file of the working copy; staged = what is already marked for the commit.
// The extra options switch off personal git settings (colours, other diff tools, other path
// prefixes) that would make the output unusable as a patch.
QStringList workingDiffArguments(bool staged, const QString &path)
{
    QStringList args = {QStringLiteral("diff"), QStringLiteral("--no-color"), QStringLiteral("--no-ext-diff"),
                        QStringLiteral("--src-prefix=a/"), QStringLiteral("--dst-prefix=b/")};
    if (staged)
        args << QStringLiteral("--cached");
    args << QStringLiteral("--") << path;
    return args;
}

QStringList selectedPaths(const QListWidget *list)
{
    QStringList paths;
    const QList<QListWidgetItem *> items = list->selectedItems();
    for (const QListWidgetItem *item : items)
        paths << item->data(NameRole).toString();
    return paths;
}

} // namespace

RepoPage::RepoPage(const QString &path, AccountStore *accounts, const GitContext &context, QWidget *parent)
    : QWidget(parent), m_path(path), m_accounts(accounts), m_queue(new RepoQueue(context, this)), m_model(new HistoryModel(this))
{
    // --- History table ----------------------------------------------------------------------
    m_history = new QTreeView(this);
    m_history->setObjectName(QStringLiteral("History"));
    m_history->setModel(m_model);
    m_history->setItemDelegate(new HistoryDelegate(m_history));
    m_history->setRootIsDecorated(false);
    m_history->setItemsExpandable(false);
    m_history->setUniformRowHeights(true);
    m_history->setAllColumnsShowFocus(true);
    m_history->setFrameShape(QFrame::NoFrame);
    m_history->setSelectionMode(QAbstractItemView::SingleSelection);
    m_history->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_history->header()->setStretchLastSection(false);
    m_history->header()->setSectionResizeMode(HistoryModel::Description, QHeaderView::Stretch);
    m_history->header()->setSectionsMovable(false);
    m_history->header()->setDefaultAlignment(Qt::AlignCenter);
    m_history->setColumnWidth(HistoryModel::Graph, 70);
    m_history->setColumnWidth(HistoryModel::Date, 140);
    m_history->setColumnWidth(HistoryModel::Author, 130);
    m_history->setColumnWidth(HistoryModel::Hash, 80);
    m_history->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_history, &QWidget::customContextMenuRequested, this, &RepoPage::showHistoryMenu);
    connect(m_history->selectionModel(), &QItemSelectionModel::currentRowChanged, this,
            [this] { onHistorySelection(); });

    // --- Diff view --------------------------------------------------------------------------
    m_diffTitle = new QLabel(this);
    m_diffTitle->setObjectName(QStringLiteral("PanelTitle"));
    m_diff = new DiffView(this);
    connect(m_diff, &DiffView::blockActionTriggered, this, &RepoPage::blockAction);
    m_diff->setObjectName(QStringLiteral("Diff"));
    // Right-click: stage, unstage or discard only the selected lines.
    m_diff->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_diff, &QWidget::customContextMenuRequested, this, &RepoPage::showDiffMenu);
    m_diff->setReadOnly(true);
    m_diff->setFrameShape(QFrame::NoFrame);
    m_diff->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_diff->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    auto *diffPanel = new QWidget(this);
    auto *diffLayout = new QVBoxLayout(diffPanel);
    diffLayout->setContentsMargins(0, 0, 0, 0);
    diffLayout->setSpacing(0);
    diffLayout->addWidget(m_diffTitle);
    diffLayout->addWidget(m_diff, 1);

    // --- Commit message ---------------------------------------------------------------------
    m_message = new QPlainTextEdit(this);
    m_message->setObjectName(QStringLiteral("Message"));
    m_message->setPlaceholderText(tr("Commit message"));
    m_message->setFixedHeight(72);
    m_message->setTabChangesFocus(true);
    m_commitNow = new QPushButton(tr("Commit"), this);
    m_commitNow->setObjectName(QStringLiteral("Primary"));
    connect(m_commitNow, &QPushButton::clicked, this, &RepoPage::commit);
    connect(m_message, &QPlainTextEdit::textChanged, this, [this] {
        updateCommitButton();
    });
    m_commitBox = new QFrame(this);
    m_commitBox->setObjectName(QStringLiteral("StatusStrip"));
    auto *commitLayout = new QHBoxLayout(m_commitBox);
    commitLayout->setContentsMargins(10, 8, 10, 8);
    commitLayout->setSpacing(10);
    // Below the message: who the commit will be signed as. Click to change it.
    m_authorButton = new QToolButton(this);
    m_authorButton->setObjectName(QStringLiteral("Flat"));
    m_authorButton->setToolTip(tr("The name and email written into your commits here. Click to change them, "
                                  "for this repository only or as your default."));
    connect(m_authorButton, &QToolButton::clicked, this, &RepoPage::chooseAuthor);
    auto *messageColumn = new QVBoxLayout;
    messageColumn->setSpacing(4);
    messageColumn->addWidget(m_message);
    messageColumn->addWidget(m_authorButton, 0, Qt::AlignLeft);
    commitLayout->addLayout(messageColumn, 1);
    m_amend = new QCheckBox(tr("Amend last commit"), this);
    m_amend->setToolTip(tr("Replace the last commit instead of adding a new one: fix its message or add "
                           "the staged files to it."));
    connect(m_amend, &QCheckBox::toggled, this, &RepoPage::amendToggled);
    auto *commitButtons = new QVBoxLayout;
    commitButtons->setSpacing(6);
    commitButtons->addStretch(1);
    commitButtons->addWidget(m_amend);
    commitButtons->addWidget(m_commitNow, 0, Qt::AlignRight);
    commitLayout->addLayout(commitButtons);

    // --- Putting it together ----------------------------------------------------------------
    auto *lower = new QSplitter(Qt::Horizontal, this);
    lower->addWidget(buildFilePanels());
    lower->addWidget(diffPanel);
    lower->setStretchFactor(0, 0);
    lower->setStretchFactor(1, 1);
    lower->setSizes({480, 520});
    lower->setChildrenCollapsible(false);

    auto *content = new QSplitter(Qt::Vertical, this);
    // --- Search bar, shown above the table in Search mode -------------------------------------
    m_searchBar = new QWidget(this);
    m_searchBar->setObjectName(QStringLiteral("PanelHeader"));
    auto *searchLayout = new QHBoxLayout(m_searchBar);
    searchLayout->setContentsMargins(10, 6, 10, 6);
    searchLayout->setSpacing(8);
    m_searchField = new QComboBox(m_searchBar);
    // The second value of each entry is what searchArguments() receives.
    m_searchField->addItem(tr("Commit message"), int(SearchField::Message));
    m_searchField->addItem(tr("Author"), int(SearchField::Author));
    m_searchField->addItem(tr("File name"), int(SearchField::File));
    m_searchField->addItem(tr("Changed text"), int(SearchField::Content));
    m_searchField->setToolTip(tr("Where to look. \"Changed text\" finds commits that added or removed the text inside a file."));
    m_searchText = new QLineEdit(m_searchBar);
    m_searchText->setObjectName(QStringLiteral("Search"));
    m_searchText->setPlaceholderText(tr("Type what to look for and press Enter"));
    m_searchText->setClearButtonEnabled(true);
    auto *searchButton = new QPushButton(tr("Search"), m_searchBar);
    searchButton->setObjectName(QStringLiteral("Small"));
    m_searchInfo = new QLabel(m_searchBar);
    m_searchInfo->setMinimumWidth(170);
    searchLayout->addWidget(m_searchField);
    searchLayout->addWidget(m_searchText, 1);
    searchLayout->addWidget(searchButton);
    searchLayout->addWidget(m_searchInfo);
    m_searchBar->setVisible(false);
    connect(m_searchText, &QLineEdit::returnPressed, this, &RepoPage::loadHistory);
    connect(searchButton, &QPushButton::clicked, this, &RepoPage::loadHistory);
    connect(m_searchField, &QComboBox::currentIndexChanged, this, &RepoPage::loadHistory);

    // --- Which branch the graph shows, above the table in History mode -------------------------
    m_branchBar = new QWidget(this);
    m_branchBar->setObjectName(QStringLiteral("PanelHeader"));
    auto *branchLayout = new QHBoxLayout(m_branchBar);
    branchLayout->setContentsMargins(10, 5, 10, 5);
    branchLayout->setSpacing(8);
    m_historyBranch = new QComboBox(m_branchBar);
    m_historyBranch->setMinimumWidth(240);
    m_historyBranch->setToolTip(tr("Look at the history of another branch without switching to it."));
    m_historyBranch->addItem(tr("All branches"), QString());
    branchLayout->addWidget(new QLabel(tr("Show"), m_branchBar));
    branchLayout->addWidget(m_historyBranch);
    branchLayout->addStretch(1);
    // "activated" fires only when the user picks an entry, not when the list is refilled.
    connect(m_historyBranch, &QComboBox::activated, this, [this] {
        m_historyLimit = HistoryLimit;
        m_selectedCommit.clear();
        loadHistory();
    });

    m_historyPanel = new QWidget(this);
    auto *historyLayout = new QVBoxLayout(m_historyPanel);
    historyLayout->setContentsMargins(0, 0, 0, 0);
    historyLayout->setSpacing(0);
    historyLayout->addWidget(m_branchBar);
    historyLayout->addWidget(m_searchBar);
    historyLayout->addWidget(m_history, 1);
    // Shown under the table when git has more commits than were asked for.
    m_historyLimit = HistoryLimit;
    m_moreBar = new QWidget(this);
    m_moreBar->setObjectName(QStringLiteral("PanelHeader"));
    auto *moreLayout = new QHBoxLayout(m_moreBar);
    moreLayout->setContentsMargins(12, 4, 12, 4);
    m_moreText = new QLabel(m_moreBar);
    auto *more = new QPushButton(tr("Load %L1 more").arg(HistoryLimit), m_moreBar);
    more->setObjectName(QStringLiteral("Small"));
    connect(more, &QPushButton::clicked, this, [this] {
        m_historyLimit += HistoryLimit;
        loadHistory();
    });
    moreLayout->addWidget(m_moreText);
    moreLayout->addStretch(1);
    moreLayout->addWidget(more);
    m_moreBar->setVisible(false);
    historyLayout->addWidget(m_moreBar);

    content->addWidget(m_historyPanel);
    content->addWidget(lower);
    content->setStretchFactor(0, 3);
    content->setStretchFactor(1, 2);
    content->setSizes({340, 300});
    content->setChildrenCollapsible(false);

    auto *right = new QWidget(this);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(0);
    rightLayout->addWidget(content, 1);
    rightLayout->addWidget(m_commitBox);

    auto *body = new QSplitter(Qt::Horizontal, this);
    body->addWidget(buildSidebar());
    m_rebasePlan = new RebasePlanView(this);
    connect(m_rebasePlan, &RebasePlanView::cancelRequested, this, [this] { m_rightStack->setCurrentIndex(0); });
    connect(m_rebasePlan, &RebasePlanView::startRequested, this, &RepoPage::startInteractiveRebase);
    connect(m_rebasePlan, &RebasePlanView::filesRequested, this, [this](const QString &id) {
        GitCommand command;
        command.workDir = m_path;
        command.args = {QStringLiteral("show"), QStringLiteral("--format="), QStringLiteral("--name-status"),
                        QStringLiteral("-z"), id};
        m_queue->run(command, this, [this, id](const GitResult &result) {
            m_rebasePlan->setFiles(id, parseNameStatus(result.out));
        });
    });
    m_rightStack = new QStackedWidget(this);
    m_rightStack->addWidget(right);
    m_rightStack->addWidget(m_rebasePlan);
    m_conflictEditor = new ConflictEditor(this);
    connect(m_conflictEditor, &ConflictEditor::cancelled, this, [this] { m_rightStack->setCurrentIndex(0); });
    connect(m_conflictEditor, &ConflictEditor::resolved, this, [this](const QString &path) {
        m_rightStack->setCurrentIndex(0);
        stagePaths({path}); // staging a file is how git is told "this conflict is resolved"
    });
    m_rightStack->addWidget(m_conflictEditor);
    // The history and blame of one file take the same place.
    m_fileHistory = new FileHistoryView(m_queue, m_path, this);
    connect(m_fileHistory, &FileHistoryView::closeRequested, this, [this] { m_rightStack->setCurrentIndex(0); });
    connect(m_fileHistory, &FileHistoryView::showCommitRequested, this, [this](const QString &commitId) {
        // Go to the History view with all branches shown, and select that commit there.
        m_historyBranch->setCurrentIndex(0);
        setMode(Mode::History);
        m_selectedCommit = commitId;
        loadHistory();
    });
    m_rightStack->addWidget(m_fileHistory);
    // So do the pull requests.
    m_pulls = new PullRequestsView(this);
    connect(m_pulls, &PullRequestsView::newRequested, this, &RepoPage::newPullRequest);
    connect(m_pulls, &PullRequestsView::settingsRequested, this, &RepoPage::settingsRequested);
    connect(m_pulls, &PullRequestsView::checkoutRequested, this, &RepoPage::checkoutPullRequest);
    connect(m_pulls, &PullRequestsView::showCommitsRequested, this, &RepoPage::showPullRequestCommits);
    connect(m_pulls, &PullRequestsView::merged, this, [this] {
        // The host changed its branches; bring the news here.
        runWrite({QStringLiteral("fetch"), QStringLiteral("--all"), QStringLiteral("--prune"), QStringLiteral("--progress")},
                 tr("Fetch"));
    });
    connect(m_pulls, &PullRequestsView::openCountChanged, this, [this](int count) {
        m_openPulls = count;
        if (m_pullsItem)
            m_pullsItem->setText(0, count > 0 ? tr("Pull requests  (%1)").arg(count) : tr("Pull requests"));
    });
    m_rightStack->addWidget(m_pulls);
    body->addWidget(m_rightStack);
    body->setStretchFactor(0, 0);
    body->setStretchFactor(1, 1);
    body->setSizes({200, 1000});
    body->setChildrenCollapsible(false);
    for (QSplitter *splitter : {lower, content, body})
        splitter->setHandleWidth(1);

    m_statusText = new QLabel(this);
    m_statusText->setEnabled(false);
    m_cancel = new QToolButton(this);
    m_cancel->setObjectName(QStringLiteral("Flat"));
    m_cancel->setText(tr("Cancel"));
    m_cancel->setVisible(false);
    connect(m_cancel, &QToolButton::clicked, this, [this] {
        if (m_running)
            m_running->cancel();
    });
    auto *statusStrip = new QFrame(this);
    statusStrip->setObjectName(QStringLiteral("StatusStrip"));
    auto *statusLayout = new QHBoxLayout(statusStrip);
    statusLayout->setContentsMargins(12, 3, 12, 3);
    statusLayout->addWidget(m_statusText, 1);
    statusLayout->addWidget(m_cancel);
    statusStrip->setFixedHeight(30);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(buildToolbar());
    layout->addWidget(body, 1);
    layout->addWidget(statusStrip);

    setMode(Mode::History);
    m_statusText->setText(QDir::toNativeSeparators(m_path));
    // The first read happens when the tab is shown; see showEvent().
}

QWidget *RepoPage::buildToolbar()
{
    m_branchPicker = new QToolButton(this);
    m_branchPicker->setObjectName(QStringLiteral("Picker"));
    m_branchPicker->setPopupMode(QToolButton::InstantPopup);
    m_branchPicker->setMinimumWidth(160);
    m_branchPicker->setToolTip(tr("Switch to another branch"));
    auto *branchMenu = new QMenu(m_branchPicker);
    m_branchPicker->setMenu(branchMenu);
    // The list is filled each time it opens, so it is always up to date.
    connect(branchMenu, &QMenu::aboutToShow, this, [this, branchMenu] {
        branchMenu->clear();
        for (const QString &branch : std::as_const(m_localBranches)) {
            QAction *action = branchMenu->addAction(branch, this, [this, branch] { checkout(branch); });
            action->setCheckable(true);
            action->setChecked(branch == m_status.branch);
        }
        branchMenu->addSeparator();
        branchMenu->addAction(tr("New branch…"), this, [this] { createBranch(); });
    });

    const auto tool = [this](const QString &text, const QString &tip) {
        auto *button = new QPushButton(text, this);
        button->setObjectName(QStringLiteral("Tool"));
        button->setToolTip(tip);
        return button;
    };
    m_commitButton = tool(tr("Commit"), tr("Review changed files and commit them"));
    m_commitButton->setObjectName(QStringLiteral("Primary"));
    m_pullButton = tool(tr("↓ Pull"), tr("Download new commits and bring this branch up to date"));
    m_pushButton = tool(tr("↑ Push"), tr("Upload this branch's new commits"));
    QPushButton *fetch = tool(tr("Fetch"), tr("Download new commits without changing your files"));
    connect(m_commitButton, &QPushButton::clicked, this, [this] {
        setMode(Mode::FileStatus);
        m_message->setFocus();
    });
    connect(m_pullButton, &QPushButton::clicked, this,
            [this] { runWrite({QStringLiteral("pull"), QStringLiteral("--progress")}, tr("Pull")); });
    connect(m_pushButton, &QPushButton::clicked, this, &RepoPage::push);
    connect(fetch, &QPushButton::clicked, this, [this] {
        runWrite({QStringLiteral("fetch"), QStringLiteral("--all"), QStringLiteral("--prune"),
                  QStringLiteral("--progress")},
                 tr("Fetch"));
    });

    const auto flat = [this](const QString &text, const QString &tip) {
        auto *button = new QToolButton(this);
        button->setObjectName(QStringLiteral("Flat"));
        button->setText(text);
        button->setToolTip(tip);
        return button;
    };
    QToolButton *branch = flat(tr("Branch"), tr("Create a new branch here"));
    m_mergeButton = flat(tr("Merge"), tr("Bring another branch's commits into this one"));
    m_stashButton = flat(tr("Stash"), tr("Put all changes aside for later and get a clean folder"));
    m_discardButton = flat(tr("Discard"), tr("Throw away changes in the selected files"));
    QToolButton *tag = flat(tr("Tag"), tr("Give the selected commit a name, for example a version"));
    QToolButton *gitFlow = flat(tr("Git-flow"), tr("Start or finish a feature, release or hotfix"));
    connect(gitFlow, &QToolButton::clicked, this, &RepoPage::openGitFlow);
    QToolButton *pullRequests = flat(tr("Pull requests"), tr("See, create and merge pull requests on the host"));
    connect(pullRequests, &QToolButton::clicked, this, &RepoPage::showPullRequests);
    QToolButton *terminal = flat(tr("Terminal"), tr("Open a terminal in the repository folder"));
    QToolButton *explorer = flat(tr("Explorer"), tr("Show the repository folder in the file manager"));
    QToolButton *settings = flat(tr("Settings"), tr("Theme, SSH client and SSH keys"));
    connect(settings, &QToolButton::clicked, this, &RepoPage::settingsRequested);
    connect(m_mergeButton, &QToolButton::clicked, this, [this] { merge(); });
    connect(m_stashButton, &QToolButton::clicked, this, &RepoPage::stash);
    connect(m_discardButton, &QToolButton::clicked, this, &RepoPage::discard);
    connect(tag, &QToolButton::clicked, this, [this] { createTag(); });
    connect(branch, &QToolButton::clicked, this, [this] { createBranch(); });
    connect(terminal, &QToolButton::clicked, this, &RepoPage::openTerminal);
    connect(explorer, &QToolButton::clicked, this,
            [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_path)); });

    // --- Keyboard shortcuts -------------------------------------------------------------------
    // A QShortcut belongs to this page and only reacts while the page is visible, so the tab in
    // front is the one that answers. Pressing the keys does the same as clicking the button
    // (click() does nothing while a button is disabled), and the tool tip shows the keys.
    using shortcuts::Command;
    const auto press = [this](Command command, QAbstractButton *button) {
        button->setToolTip(shortcuts::withKeys(button->toolTip(), command));
        connect(new QShortcut(shortcuts::sequence(command), this), &QShortcut::activated, button,
                [button] { button->click(); });
    };
    press(Command::Commit, m_commitButton);
    press(Command::Pull, m_pullButton);
    press(Command::Push, m_pushButton);
    press(Command::Fetch, fetch);
    press(Command::Branch, branch);
    press(Command::Merge, m_mergeButton);
    press(Command::Stash, m_stashButton);
    press(Command::Tag, tag);
    const auto key = [this](Command command, auto &&action) {
        connect(new QShortcut(shortcuts::sequence(command), this), &QShortcut::activated, this, action);
    };
    key(Command::FileStatus, [this] { setMode(Mode::FileStatus); });
    key(Command::History, [this] { setMode(Mode::History); });
    key(Command::Search, [this] { setMode(Mode::Search); });
    key(Command::Refresh, [this] { refresh(); });
    key(Command::CommitNow, [this] {
        if (m_mode == Mode::FileStatus && m_rightStack->currentIndex() == 0)
            m_commitNow->click();
    });

    auto *strip = new QFrame(this);
    strip->setObjectName(QStringLiteral("ToolStrip"));
    auto *layout = new QHBoxLayout(strip);
    layout->setContentsMargins(12, 7, 12, 7);
    layout->setSpacing(6);
    layout->addWidget(m_branchPicker);
    layout->addWidget(m_commitButton);
    layout->addWidget(m_pullButton);
    layout->addWidget(m_pushButton);
    layout->addWidget(fetch);
    layout->addWidget(divider(this));
    // The text-only buttons carry their own padding, so they sit side by side without extra gaps.
    auto *actions = new QHBoxLayout;
    actions->setSpacing(0);
    for (QToolButton *button : {branch, m_mergeButton, m_stashButton, m_discardButton, tag, gitFlow, pullRequests})
        actions->addWidget(button);
    layout->addLayout(actions);
    layout->addStretch(1);
    auto *places = new QHBoxLayout;
    places->setSpacing(0);
    for (QToolButton *button : {terminal, explorer, settings})
        places->addWidget(button);
    layout->addLayout(places);
    return strip;
}

QWidget *RepoPage::buildSidebar()
{
    // Coming back to Vetka from an editor or another program: files may have changed there, so
    // read the repository again. Only the tab that is on screen does this.
    connect(qApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive && isVisible())
            refresh();
    });

    // And while Vetka stays in front: every few seconds ask git for the status only, which is
    // cheap, and re-read everything when the answer differs from the last one. That catches
    // files saved in an editor and commits made on the command line.
    auto *watch = new QTimer(this);
    watch->setInterval(4000);
    connect(watch, &QTimer::timeout, this, &RepoPage::checkForOutsideChanges);
    watch->start();

    m_sidebar = new SideTree(this);
    m_sidebar->setObjectName(QStringLiteral("Side"));
    m_sidebar->setHeaderHidden(true);
    m_sidebar->setRootIsDecorated(false);
    m_sidebar->setItemsExpandable(false);
    m_sidebar->setIndentation(14);
    m_sidebar->setFrameShape(QFrame::NoFrame);
    m_sidebar->setMinimumWidth(160);
    m_sidebar->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_sidebar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_sidebar, &QTreeWidget::customContextMenuRequested, this, &RepoPage::showSidebarMenu);
    connect(m_sidebar, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) { sidebarClicked(item); });
    connect(m_sidebar, &QTreeWidget::itemDoubleClicked, this,
            [this](QTreeWidgetItem *item) { sidebarActivated(item); });

    // Typing here narrows branches, tags, remotes and stashes to the names that contain the text.
    m_sideFilter = new QLineEdit(this);
    m_sideFilter->setObjectName(QStringLiteral("SideFilter"));
    m_sideFilter->setPlaceholderText(tr("Filter branches, tags…"));
    m_sideFilter->setClearButtonEnabled(true);
    connect(m_sideFilter, &QLineEdit::textChanged, this, [this] { applySidebarFilter(); });

    // Which sections the user folded is remembered between runs, for all repositories.
    const QStringList folded = QSettings().value(QStringLiteral("sidebar/collapsed")).toStringList();
    m_collapsedSections = QSet<QString>(folded.begin(), folded.end());

    auto *panel = new QFrame(this);
    panel->setObjectName(QStringLiteral("SideBox"));
    panel->setMinimumWidth(160);
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *filterRow = new QHBoxLayout;
    filterRow->setContentsMargins(8, 8, 8, 4);
    filterRow->addWidget(m_sideFilter);
    layout->addLayout(filterRow);
    layout->addWidget(m_sidebar, 1);
    return panel;
}

void RepoPage::applySidebarFilter()
{
    const QString filter = m_sideFilter->text().trimmed();
    for (int i = 0; i < m_sidebar->topLevelItemCount(); ++i) {
        QTreeWidgetItem *section = m_sidebar->topLevelItem(i);
        const QString title = section->data(0, TitleRole).toString();
        if (title.isEmpty())
            continue; // WORKSPACE: always open, never filtered

        int shown = 0;
        for (int j = 0; j < section->childCount(); ++j)
            filterSideItem(section->child(j), filter, false, shown);

        // While a filter is typed every section opens, so that no match stays hidden.
        const bool open = !filter.isEmpty() || !m_collapsedSections.contains(title);
        section->setExpanded(open);
        section->setText(0, QStringLiteral("%1 %2  %3").arg(open ? QStringLiteral("▾") : QStringLiteral("▸"), title)
                                .arg(shown));
    }
}

namespace {

// True when the checked-out branch is somewhere below this folder row, however deep.
bool holdsCheckedOutBranch(const QTreeWidgetItem *folder)
{
    for (int i = 0; i < folder->childCount(); ++i) {
        const QTreeWidgetItem *child = folder->child(i);
        const bool isFolder = child->data(0, KindRole).toInt() == SideFolder;
        if (isFolder ? holdsCheckedOutBranch(child) : child->data(0, CurrentRole).toBool())
            return true;
    }
    return false;
}

} // namespace

// Shows or hides one sidebar row and everything below it, and returns whether it is shown.
// "int &shown" is a reference: the function adds to the caller's counter (like "ref int" in C#).
bool RepoPage::filterSideItem(QTreeWidgetItem *item, const QString &filter, bool parentMatched, int &shown)
{
    const int kind = item->data(0, KindRole).toInt();
    if (kind == SideFolder) {
        // A folder is only a grouping: it shows while something inside it shows.
        bool any = false;
        for (int i = 0; i < item->childCount(); ++i)
            any = filterSideItem(item->child(i), filter, parentMatched, shown) || any;
        const bool open = !filter.isEmpty() || !m_collapsedSections.contains(item->data(0, NameRole).toString());
        item->setHidden(!any);
        item->setExpanded(open);
        item->setText(0, (open ? QStringLiteral("▾ ") : QStringLiteral("▸ ")) + item->data(0, TitleRole).toString());
        // A folded folder takes over the dot of the checked-out branch inside it.
        item->setData(0, CurrentRole, !open && holdsCheckedOutBranch(item));
        return any;
    }

    // A remote stays when one of its branches matches; a matching remote shows all its branches.
    const bool match = parentMatched || item->data(0, NameRole).toString().contains(filter, Qt::CaseInsensitive);
    bool anyChild = false;
    int below = 0; // branches of a remote are not counted in the heading
    for (int i = 0; i < item->childCount(); ++i)
        anyChild = filterSideItem(item->child(i), filter, match, below) || anyChild;
    const bool visible = match || anyChild;
    item->setHidden(!visible);
    shown += visible ? 1 : 0;
    return visible;
}

QWidget *RepoPage::buildFilePanels()
{
    const auto header = [this](QLabel *&title, QPushButton *&button) {
        auto *bar = new QFrame(this);
        bar->setObjectName(QStringLiteral("PanelHeader"));
        title = new QLabel(bar);
        button = new QPushButton(bar);
        button->setObjectName(QStringLiteral("Small"));
        auto *layout = new QHBoxLayout(bar);
        layout->setContentsMargins(10, 4, 8, 4);
        layout->addWidget(title, 1);
        layout->addWidget(button);
        return bar;
    };
    const auto fileList = [this]() {
        auto *list = new QListWidget(this);
        list->setObjectName(QStringLiteral("Files"));
        list->setFrameShape(QFrame::NoFrame);
        list->setItemDelegate(new FileDelegate(list));
        list->setSelectionMode(QAbstractItemView::ExtendedSelection);
        list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        return list;
    };

    QPushButton *secondButton = nullptr;
    QWidget *firstHeader = header(m_firstTitle, m_firstButton);
    m_secondHeader = header(m_secondTitle, secondButton);
    m_firstButton->setText(tr("Unstage all"));
    secondButton->setText(tr("Stage all"));
    m_firstList = fileList();
    m_secondList = fileList();

    connect(m_firstButton, &QPushButton::clicked, this,
            [this] { runWrite({QStringLiteral("reset"), QStringLiteral("-q")}, tr("Unstage all")); });
    connect(secondButton, &QPushButton::clicked, this,
            [this] { runWrite({QStringLiteral("add"), QStringLiteral("-A")}, tr("Stage all")); });
    // Double-click moves a file to the other list; a single click shows what changed in it.
    connect(m_firstList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        if (m_showingWorkingCopy)
            unstagePaths({item->data(NameRole).toString()});
    });
    connect(m_secondList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        // A file in conflict opens the conflict editor; any other file is staged.
        if (item->data(LetterRole).toChar() == QLatin1Char('U'))
            openConflictEditor(item->data(NameRole).toString());
        else
            stagePaths({item->data(NameRole).toString()});
    });
    connect(m_firstList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
        if (item)
            showFileDiff(m_firstList);
    });
    connect(m_secondList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *item) {
        if (item)
            showFileDiff(m_secondList);
    });
    connect(m_firstList, &QListWidget::itemClicked, this, [this] { showFileDiff(m_firstList); });
    connect(m_secondList, &QListWidget::itemClicked, this, [this] { showFileDiff(m_secondList); });

    // Right-click: stage or unstage everything that is selected.
    m_firstList->setContextMenuPolicy(Qt::CustomContextMenu);
    m_secondList->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_firstList, &QListWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        if (m_firstList->selectedItems().isEmpty())
            return;
        QMenu menu(this);
        // The same list shows staged files, or the files of a commit picked in the history.
        if (m_showingWorkingCopy) {
            menu.addAction(tr("Unstage selected"), this, [this] { unstagePaths(selectedPaths(m_firstList)); });
            menu.addSeparator();
        }
        addFileHistoryActions(&menu, m_firstList);
        menu.exec(m_firstList->viewport()->mapToGlobal(position));
    });
    connect(m_secondList, &QListWidget::customContextMenuRequested, this, [this](const QPoint &position) {
        if (m_secondList->selectedItems().isEmpty())
            return;
        QMenu menu(this);
        // Files in conflict (marked U) get shortcuts that take one whole side.
        QStringList conflicted;
        const QList<QListWidgetItem *> chosen = m_secondList->selectedItems();
        for (const QListWidgetItem *item : chosen) {
            if (item->data(LetterRole).toChar() == QLatin1Char('U'))
                conflicted << item->data(NameRole).toString();
        }
        if (!conflicted.isEmpty()) {
            if (conflicted.size() == 1) {
                const QString only = conflicted.first();
                menu.addAction(tr("Resolve in the conflict editor…"), this, [this, only] { openConflictEditor(only); });
            }
            QAction *mine = menu.addAction(tr("Resolve using my version"), this,
                                           [this, conflicted] { takeConflictSide(true, conflicted); });
            mine->setToolTip(rebasing() ? tr("Keep the file as it is in your commit that is being moved")
                                        : tr("Keep the file as it is on the current branch"));
            QAction *other = menu.addAction(tr("Resolve using the other version"), this,
                                            [this, conflicted] { takeConflictSide(false, conflicted); });
            other->setToolTip(rebasing() ? tr("Keep the file as it is on the branch you rebase onto")
                                         : tr("Keep the file as it comes from the other branch or commit"));
            menu.addAction(tr("Mark as resolved"), this, [this, conflicted] { stagePaths(conflicted); })
                ->setToolTip(tr("Use the file as it is on disk now, after you fixed it by hand"));
            menu.setToolTipsVisible(true);
            menu.addSeparator();
        }
        menu.addAction(tr("Stage selected"), this, [this] { stagePaths(selectedPaths(m_secondList)); });
        menu.addSeparator();
        menu.addAction(tr("Discard changes…"), this, &RepoPage::discard);
        menu.addSeparator();
        addFileHistoryActions(&menu, m_secondList);
        menu.exec(m_secondList->viewport()->mapToGlobal(position));
    });

    auto *panel = new QWidget(this);
    panel->setMinimumWidth(260);
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(firstHeader);
    layout->addWidget(m_firstList, 1);
    layout->addWidget(m_secondHeader);
    layout->addWidget(m_secondList, 1);
    return panel;
}

void RepoPage::setGitContext(const GitContext &context)
{
    m_queue->setContext(context);
}

void RepoPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // Coming back to this tab: files may have changed in the meantime.
    if (!event->spontaneous())
        refresh();
}

void RepoPage::checkForOutsideChanges()
{
    // Not for hidden tabs, not while Vetka is in the background (coming back refreshes anyway),
    // not while git is busy for us, and not under an open menu or dialog, which may still point
    // at rows that a refresh would rebuild.
    if (!isVisible() || m_watchBusy || m_running || QGuiApplication::applicationState() != Qt::ApplicationActive
        || QApplication::activeModalWidget() || QApplication::activePopupWidget())
        return;
    GitCommand status;
    // "--no-optional-locks": only look, never touch git's own files, so this background check
    // cannot get in the way of a git command typed in a terminal at the same moment.
    status.args = QStringList{QStringLiteral("--no-optional-locks")} + statusArguments();
    status.workDir = m_path;
    m_watchBusy = true;
    m_queue->run(status, this, [this](const GitResult &result) {
        m_watchBusy = false;
        if (result.ok() && result.out != m_statusRaw)
            refresh();
    });
}

// --- Reading the repository ---------------------------------------------------------------------

void RepoPage::refresh()
{
    GitCommand status;
    status.args = statusArguments();
    status.workDir = m_path;
    m_queue->run(status, this, [this](const GitResult &result) { onStatus(result); });

    // Who commits here: the user's default author or one set for this repository.
    GitCommand author;
    author.args = authorSettingsArguments();
    author.workDir = m_path;
    m_queue->run(author, this, [this](const GitResult &result) {
        // git ends with code 1 when nothing is set at all; that is an answer, not a failure.
        m_authorSettings = parseAuthorSettings(QString::fromUtf8(result.out));
        const Author effective = m_authorSettings.effective();
        if (effective.name.isEmpty() || effective.email.isEmpty())
            m_authorButton->setText(tr("Author not set · click to set"));
        else if (m_authorSettings.usesRepositoryAuthor())
            m_authorButton->setText(tr("Author: %1 · this repository only").arg(effective.display()));
        else
            m_authorButton->setText(tr("Author: %1").arg(effective.display()));
    });

    // Branches, remotes and stashes are three small reads; the sidebar is rebuilt when all
    // three have answered.
    struct Parts {
        GitResult refs, remotes, stashes;
        int remaining = 3;
    };
    auto parts = std::make_shared<Parts>();
    const auto done = [this, parts] {
        if (--parts->remaining == 0)
            onRefs(parts->refs, parts->remotes, parts->stashes);
    };
    GitCommand refs;
    refs.workDir = m_path;
    refs.args = {QStringLiteral("for-each-ref"), QStringLiteral("--format=%(refname)"),
                 QStringLiteral("refs/heads"), QStringLiteral("refs/remotes"), QStringLiteral("refs/tags")};
    m_queue->run(refs, this, [parts, done](const GitResult &result) {
        parts->refs = result;
        done();
    });
    GitCommand remotes;
    remotes.workDir = m_path;
    remotes.args = {QStringLiteral("remote")};
    m_queue->run(remotes, this, [parts, done](const GitResult &result) {
        parts->remotes = result;
        done();
    });
    // While a merge, cherry-pick or revert waits on conflicts, git keeps a marker file for it.
    // This asks git where those three files would be; which one exists tells what is going on.
    GitCommand merging;
    merging.workDir = m_path;
    merging.args = {QStringLiteral("rev-parse"), QStringLiteral("--git-path"), QStringLiteral("MERGE_HEAD"),
                    QStringLiteral("--git-path"), QStringLiteral("CHERRY_PICK_HEAD"),
                    QStringLiteral("--git-path"), QStringLiteral("REVERT_HEAD"),
                    // A rebase keeps its notes in one of two folders, depending on how it runs.
                    QStringLiteral("--git-path"), QStringLiteral("rebase-merge"),
                    QStringLiteral("--git-path"), QStringLiteral("rebase-apply")};
    m_queue->run(merging, this, [this](const GitResult &result) {
        const QStringList markers = QString::fromUtf8(result.out).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        const QStringList commands = {QStringLiteral("merge"), QStringLiteral("cherry-pick"), QStringLiteral("revert"),
                                      QStringLiteral("rebase"), QStringLiteral("rebase")};
        m_merging = false;
        for (int i = 0; result.ok() && i < markers.size() && i < commands.size(); ++i) {
            if (QFile::exists(QDir(m_path).absoluteFilePath(markers.at(i).trimmed()))) {
                m_merging = true;
                m_pendingCommand = commands.at(i);
                break;
            }
        }
        m_mergeButton->setText(m_merging ? tr("Abort %1").arg(m_pendingCommand) : tr("Merge"));
        if (m_merging && m_amend->isChecked())
            m_amend->setChecked(false);
        m_amend->setEnabled(!m_merging);
        // A rebase is not finished with a commit of its own; the button continues it instead.
        m_message->setEnabled(!rebasing());
        m_message->setPlaceholderText(rebasing() ? tr("Resolve the conflicts, then press \"Continue rebase\"")
                                                 : tr("Commit message"));
        if (!m_amend->isChecked())
            m_commitNow->setText(rebasing() ? tr("Continue rebase") : tr("Commit"));
        updateCommitButton();
        // After "Abort merge" the message git suggested for the merge is no longer wanted.
        if (!m_merging && !m_mergeMessage.isEmpty() && m_message->toPlainText() == m_mergeMessage)
            m_message->clear();
        if (!m_merging)
            m_mergeMessage.clear();
        if (!m_merging || rebasing() || !m_message->toPlainText().isEmpty())
            return;
        // Git has already prepared a message for the merge commit; offer it in the message box.
        GitCommand where;
        where.workDir = m_path;
        where.args = {QStringLiteral("rev-parse"), QStringLiteral("--git-path"), QStringLiteral("MERGE_MSG")};
        m_queue->run(where, this, [this](const GitResult &location) {
            QFile file(QDir(m_path).absoluteFilePath(QString::fromUtf8(location.out).trimmed()));
            QString text = tr("Merge");
            if (location.ok() && file.open(QIODevice::ReadOnly)) {
                // Lines starting with "#" are git's notes to the user, not part of the message.
                QStringList lines;
                const QStringList all = QString::fromUtf8(file.readAll()).split(QLatin1Char('\n'));
                for (const QString &line : all) {
                    if (!line.startsWith(QLatin1Char('#')))
                        lines << line;
                }
                if (!lines.join(QLatin1Char('\n')).trimmed().isEmpty())
                    text = lines.join(QLatin1Char('\n')).trimmed();
            }
            if (m_merging && m_message->toPlainText().isEmpty()) {
                m_mergeMessage = text;
                m_message->setPlainText(text);
            }
        });
    });

    GitCommand stashes;
    stashes.workDir = m_path;
    stashes.args = {QStringLiteral("stash"), QStringLiteral("list"), QStringLiteral("--format=%gd: %gs")};
    m_queue->run(stashes, this, [parts, done](const GitResult &result) {
        parts->stashes = result;
        done();
    });
}

void RepoPage::onStatus(const GitResult &result)
{
    if (!result.ok()) {
        m_statusText->setText(tr("Could not read the repository: %1").arg(QString::fromUtf8(result.err).trimmed()));
        return;
    }
    m_status = parseStatus(result.out);
    m_statusRaw = result.out; // kept to notice changes made outside Vetka

    const QString branch = m_status.detached() ? tr("detached %1").arg(m_status.headCommit.left(8))
                                               : m_status.branch;
    m_branchPicker->setText(QStringLiteral("⑂  %1   ▾").arg(branch));
    const int pending = m_status.pending();
    m_commitButton->setText(pending > 0 ? tr("Commit  (%1)").arg(pending) : tr("Commit"));
    m_pushButton->setText(m_status.ahead > 0 ? tr("↑ Push  (%1)").arg(m_status.ahead) : tr("↑ Push"));
    m_pullButton->setText(m_status.behind > 0 ? tr("↓ Pull  (%1)").arg(m_status.behind) : tr("↓ Pull"));
    if (m_fileStatusItem)
        m_fileStatusItem->setText(0, pending > 0 ? tr("File status  (%1)").arg(pending) : tr("File status"));
    updateCommitButton();
    m_stashButton->setEnabled(pending > 0);
    m_discardButton->setEnabled(m_status.unstaged + m_status.untracked + m_status.conflicted > 0);

    if (m_showingWorkingCopy)
        fillWorkingLists();

    // The history depends on the status: it decides whether "Uncommitted changes" is shown.
    loadHistory();
}

void RepoPage::loadHistory()
{
    const bool search = m_mode == Mode::Search;
    const QString text = m_searchText->text().trimmed();
    if (search && text.isEmpty()) {
        m_model->setHistory({}, 0);
        m_searchInfo->clear();
        showNothing(tr("Type something above to search the history"));
        return;
    }
    GitCommand log;
    log.workDir = m_path;
    if (search) {
        log.args = searchArguments(SearchField(m_searchField->currentData().toInt()), text, SearchLimit);
        m_searchInfo->setText(tr("Searching…"));
    } else {
        log.args = logArguments(m_historyLimit, m_historyBranch->currentData().toString());
    }
    // "search" travels with the request: when the answer arrives after the user has switched
    // between History and Search, onLog() can tell that it is out of date.
    m_queue->run(log, this, [this, search](const GitResult &logResult) { onLog(logResult, search); });
}

void RepoPage::onLog(const GitResult &result, bool search)
{
    if (search != (m_mode == Mode::Search))
        return;
    // A brand-new repository has no commits and "git log" fails; that is simply an empty list.
    const QList<Commit> commits = result.ok() ? parseLog(result.out) : QList<Commit>();
    const QString wanted = m_selectedCommit;
    m_moreBar->setVisible(!search && commits.size() >= m_historyLimit);
    m_moreText->setText(tr("Showing the newest %L1 commits. Older ones are not loaded.").arg(commits.size()));
    if (search) {
        // Search results are a plain list: no "Uncommitted changes" row and no branch lines,
        // because the commits between the matches are missing.
        m_model->setHistory(commits, 0);
        if (!result.ok())
            m_searchInfo->setText(tr("The search failed"));
        else if (commits.size() >= SearchLimit)
            m_searchInfo->setText(tr("First %1 commits found").arg(SearchLimit));
        else
            m_searchInfo->setText(commits.size() == 1 ? tr("1 commit found")
                                                      : tr("%1 commits found").arg(commits.size()));
        if (commits.isEmpty()) {
            showNothing(result.ok() ? tr("No commit matches") : QString::fromUtf8(result.err).trimmed());
            return;
        }
        const int row = qMax(0, m_model->rowOfCommit(wanted));
        m_history->setCurrentIndex(m_model->index(row, 0));
        onHistorySelection();
        return;
    }
    m_model->setHistory(commits, m_status.pending());
    m_history->setColumnWidth(HistoryModel::Graph,
                              qBound(60, 2 * HistoryDelegate::GraphMargin
                                             + m_model->graphWidth() * HistoryDelegate::LaneWidth,
                                     220));

    // Put the selection back where it was; a fresh page starts on the first row.
    int row = wanted.isEmpty() ? -1 : m_model->rowOfCommit(wanted);
    if (row < 0 && m_model->rowCount() > 0)
        row = 0;
    if (row >= 0)
        m_history->setCurrentIndex(m_model->index(row, 0));
    else
        showWorkingCopy();
    if (m_mode == Mode::FileStatus && !m_showingWorkingCopy)
        showWorkingCopy();
}

void RepoPage::onRefs(const GitResult &refs, const GitResult &remotes, const GitResult &stashes)
{
    QStringList branches, tags, remoteBranches;
    const QStringList names = QString::fromUtf8(refs.out).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &name : names) {
        if (name.startsWith(QLatin1String("refs/heads/")))
            branches << name.mid(11);
        else if (name.startsWith(QLatin1String("refs/tags/")))
            tags << name.mid(10);
        else if (name.startsWith(QLatin1String("refs/remotes/")) && !name.endsWith(QLatin1String("/HEAD")))
            remoteBranches << name.mid(13);
    }
    m_localBranches = branches;
    m_remoteBranches = remoteBranches;
    m_remotes = QString::fromUtf8(remotes.out).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    const QStringList stashList = QString::fromUtf8(stashes.out).split(QLatin1Char('\n'), Qt::SkipEmptyParts);

    // The "Show" list above the graph: same branches, keeping what was chosen if it still exists.
    {
        const QString chosen = m_historyBranch->currentData().toString();
        m_historyBranch->clear();
        m_historyBranch->addItem(tr("All branches"), QString());
        m_historyBranch->addItem(m_status.detached() ? tr("Current commit") : tr("Current branch (%1)").arg(m_status.branch),
                                 QStringLiteral("HEAD"));
        if (!branches.isEmpty())
            m_historyBranch->insertSeparator(m_historyBranch->count());
        for (const QString &branch : std::as_const(branches))
            m_historyBranch->addItem(branch, QStringLiteral("refs/heads/") + branch);
        if (!remoteBranches.isEmpty())
            m_historyBranch->insertSeparator(m_historyBranch->count());
        for (const QString &branch : std::as_const(remoteBranches))
            m_historyBranch->addItem(branch, QStringLiteral("refs/remotes/") + branch);
        const int index = m_historyBranch->findData(chosen);
        m_historyBranch->setCurrentIndex(qMax(0, index));
        // The chosen branch was deleted: fall back to all branches and read the history again.
        if (index < 0 && !chosen.isEmpty() && m_mode == Mode::History)
            loadHistory();
    }

    m_sidebar->clear();
    QFont headerFont = m_sidebar->font();
    headerFont.setPointSizeF(headerFont.pointSizeF() * 0.85);
    headerFont.setBold(true);
    headerFont.setLetterSpacing(QFont::PercentageSpacing, 106);
    const auto section = [&](const QString &title, bool foldable = true) {
        auto *item = new QTreeWidgetItem(m_sidebar, {title});
        if (foldable) {
            item->setData(0, TitleRole, title);
            item->setToolTip(0, tr("Click to fold or unfold"));
        }
        item->setData(0, KindRole, SideHeader);
        item->setFlags(Qt::ItemIsEnabled); // a heading cannot be selected
        item->setFont(0, headerFont);
        item->setForeground(0, palette().color(QPalette::PlaceholderText));
        return item;
    };
    const auto entry = [](QTreeWidgetItem *parent, const QString &text, SideKind kind, const QString &name = {}) {
        auto *item = new QTreeWidgetItem(parent, {text});
        item->setData(0, KindRole, kind);
        item->setData(0, NameRole, name);
        item->setToolTip(0, name);
        return item;
    };

    // Puts "feature/login" below a folder row "feature" (made on first use), so long lists of
    // branches stay short. "group" keeps folders of different sections and remotes apart.
    const auto nested = [&](QTreeWidgetItem *parent, const QString &group, const QString &shownName,
                            SideKind kind, const QString &name) {
        const QStringList parts = shownName.split(QLatin1Char('/'));
        QString key = QStringLiteral("folder:") + group;
        for (int i = 0; i + 1 < parts.size(); ++i) {
            key += QLatin1Char('/') + parts.at(i);
            QTreeWidgetItem *folder = nullptr;
            for (int j = 0; j < parent->childCount() && !folder; ++j) {
                if (parent->child(j)->data(0, NameRole).toString() == key)
                    folder = parent->child(j);
            }
            if (!folder) {
                folder = new QTreeWidgetItem(parent, {parts.at(i)});
                folder->setData(0, KindRole, SideFolder);
                folder->setData(0, NameRole, key);
                folder->setData(0, TitleRole, parts.at(i));
                folder->setFlags(Qt::ItemIsEnabled); // like a heading: click folds, cannot be selected
            }
            parent = folder;
        }
        return entry(parent, parts.last(), kind, name);
    };

    QTreeWidgetItem *workspace = section(tr("WORKSPACE"), false);
    const int pending = m_status.pending();
    m_fileStatusItem = entry(workspace, pending > 0 ? tr("File status  (%1)").arg(pending) : tr("File status"),
                             SideFileStatus);
    m_historyItem = entry(workspace, tr("History"), SideHistory);
    m_searchItem = entry(workspace, tr("Search"), SideSearch);
    m_pullsItem = entry(workspace, m_openPulls > 0 ? tr("Pull requests  (%1)").arg(m_openPulls) : tr("Pull requests"),
                        SidePullRequests);

    QTreeWidgetItem *branchSection = section(tr("BRANCHES"));
    for (const QString &branch : std::as_const(branches)) {
        const bool current = branch == m_status.branch;
        QTreeWidgetItem *item = nested(branchSection, QStringLiteral("local"), branch, SideBranch, branch);
        if (current) {
            item->setData(0, CurrentRole, true); // SideTree draws the dot
            item->setToolTip(0, tr("%1 (checked out)").arg(branch));
            QFont bold = m_sidebar->font();
            bold.setBold(true);
            item->setFont(0, bold);
        }
    }
    QTreeWidgetItem *tagSection = section(tr("TAGS"));
    for (const QString &tag : std::as_const(tags))
        entry(tagSection, tag, SideTag, tag);
    QTreeWidgetItem *remoteSection = section(tr("REMOTES"));
    for (const QString &remote : std::as_const(m_remotes)) {
        QTreeWidgetItem *remoteItem = entry(remoteSection, remote, SideRemote, remote);
        for (const QString &branch : std::as_const(remoteBranches)) {
            if (branch.startsWith(remote + QLatin1Char('/')))
                nested(remoteItem, remote, branch.mid(remote.size() + 1), SideRemoteBranch, branch);
        }
    }
    QTreeWidgetItem *stashSection = section(tr("STASHES"));
    for (const QString &stash : stashList)
        entry(stashSection, stash, SideStash, stash);

    m_sidebar->expandAll();
    applySidebarFilter();
    m_sidebar->setCurrentItem(viewItem());
}

// --- What the lower half shows ------------------------------------------------------------------

void RepoPage::setMode(Mode mode)
{
    // History and Search share the table but fill it differently, so moving between them
    // (or from File status back to the one that was not loaded) means asking git again.
    const bool wasSearch = m_tableHoldsSearch;
    m_mode = mode;
    m_rightStack->setCurrentIndex(0); // leave the rebase plan, if it was open
    m_historyPanel->setVisible(mode != Mode::FileStatus);
    m_searchBar->setVisible(mode == Mode::Search);
    m_branchBar->setVisible(mode == Mode::History);
    m_history->setColumnHidden(HistoryModel::Graph, mode == Mode::Search);
    if (mode == Mode::FileStatus) {
        showWorkingCopy();
    } else if ((mode == Mode::Search) != wasSearch) {
        m_tableHoldsSearch = mode == Mode::Search;
        m_selectedCommit.clear();
        loadHistory();
    } else {
        onHistorySelection();
    }
    if (mode == Mode::Search) {
        m_searchText->setFocus();
        m_searchText->selectAll();
    }
    QTreeWidgetItem *item = mode == Mode::FileStatus ? m_fileStatusItem
                            : mode == Mode::Search ? m_searchItem : m_historyItem;
    if (item)
        m_sidebar->setCurrentItem(item);
}

void RepoPage::showNothing(const QString &text)
{
    m_showingWorkingCopy = false;
    m_shownCommit.clear();
    m_diffKey.clear();
    m_firstList->clear();
    m_firstTitle->setText(tr("Files"));
    m_firstButton->setVisible(false);
    m_secondHeader->setVisible(false);
    m_secondList->setVisible(false);
    m_commitBox->setVisible(false);
    m_diffTitle->setText(text);
    setDiffText(QString());
}

void RepoPage::onHistorySelection()
{
    if (m_mode == Mode::FileStatus)
        return;
    const QModelIndex current = m_history->currentIndex();
    if (!current.isValid())
        return;
    if (const Commit *commit = m_model->commitAt(current.row())) {
        m_selectedCommit = commit->id;
        showCommit(*commit);
    } else {
        m_selectedCommit.clear();
        showWorkingCopy();
    }
}

void RepoPage::showWorkingCopy()
{
    m_showingWorkingCopy = true;
    m_shownCommit.clear();
    m_firstButton->setVisible(true);
    m_secondHeader->setVisible(true);
    m_secondList->setVisible(true);
    m_commitBox->setVisible(true);
    fillWorkingLists();
}

void RepoPage::fillWorkingLists()
{
    // Remember what was selected so a refresh does not make the diff jump away.
    const QString key = m_diffKey;
    m_firstList->clear();
    m_secondList->clear();
    for (const StatusEntry &file : std::as_const(m_status.files)) {
        if (file.staged()) {
            auto *item = new QListWidgetItem(QDir::toNativeSeparators(file.path), m_firstList);
            item->setData(NameRole, file.path);
            item->setData(LetterRole, file.index);
        }
        if (file.unstaged()) {
            auto *item = new QListWidgetItem(QDir::toNativeSeparators(file.path), m_secondList);
            item->setData(NameRole, file.path);
            item->setData(LetterRole, file.work);
        }
    }
    m_firstTitle->setText(tr("Staged files  (%1)").arg(m_firstList->count()));
    m_secondTitle->setText(tr("Unstaged files  (%1)").arg(m_secondList->count()));
    m_firstButton->setEnabled(m_firstList->count() > 0);

    // Select the same file again, or the first one there is.
    QListWidget *list = key.startsWith(QLatin1String("staged:")) ? m_firstList : m_secondList;
    QListWidgetItem *again = nullptr;
    const QString path = key.section(QLatin1Char(':'), 1);
    for (int i = 0; i < list->count(); ++i) {
        if (list->item(i)->data(NameRole).toString() == path)
            again = list->item(i);
    }
    m_diffKey.clear();
    if (again) {
        list->setCurrentItem(again);
    } else if (m_secondList->count() > 0) {
        m_secondList->setCurrentRow(0);
    } else if (m_firstList->count() > 0) {
        m_firstList->setCurrentRow(0);
    } else {
        m_diffTitle->setText(tr("Nothing to commit"));
        setDiffText(QString());
    }
}

void RepoPage::showCommit(const Commit &commit)
{
    if (!m_showingWorkingCopy && m_shownCommit == commit.id)
        return;
    m_showingWorkingCopy = false;
    m_shownCommit = commit.id;
    m_diffKey.clear();
    m_firstButton->setVisible(false);
    m_secondHeader->setVisible(false);
    m_secondList->setVisible(false);
    m_commitBox->setVisible(false);
    m_firstList->clear();
    m_firstTitle->setText(tr("Files changed"));
    m_diffTitle->setText(commit.subject);
    setDiffText(QString());

    GitCommand command;
    command.workDir = m_path;
    // For a merge, compare with the branch that was merged into.
    command.args = {QStringLiteral("show"), QStringLiteral("--format="), QStringLiteral("--name-status"),
                    QStringLiteral("-z"), QStringLiteral("--diff-merges=first-parent"), commit.id};
    const QString id = commit.id;
    m_queue->run(command, this, [this, id](const GitResult &result) {
        if (m_shownCommit != id || m_showingWorkingCopy)
            return; // the user moved on while git was working
        const QList<ChangedFile> files = parseNameStatus(result.out);
        for (const ChangedFile &file : files) {
            auto *item = new QListWidgetItem(QDir::toNativeSeparators(file.path), m_firstList);
            item->setData(NameRole, file.path);
            item->setData(LetterRole, file.status);
        }
        m_firstTitle->setText(tr("Files changed  (%1)").arg(files.size()));
        if (m_firstList->count() > 0)
            m_firstList->setCurrentRow(0);
    });
}

void RepoPage::showFileDiff(QListWidget *list)
{
    const QListWidgetItem *item = list->currentItem();
    if (!item)
        return;
    const QString path = item->data(NameRole).toString();
    const bool first = list == m_firstList;
    // Only one of the two lists shows a selection at a time.
    QListWidget *other = first ? m_secondList : m_firstList;
    if (m_showingWorkingCopy && !other->selectedItems().isEmpty()) {
        const QSignalBlocker blocker(other);
        other->clearSelection();
        other->setCurrentItem(nullptr);
    }

    const QString key = (m_showingWorkingCopy ? (first ? QStringLiteral("staged:") : QStringLiteral("work:"))
                                              : m_shownCommit + QLatin1Char(':'))
                        + path;
    if (key == m_diffKey)
        return;
    m_diffKey = key;
    m_diffTitle->setText(QDir::toNativeSeparators(path));

    GitCommand command;
    command.workDir = m_path;
    bool exitOneIsFine = false;
    DiffKind kind = DiffKind::Other;
    if (!m_showingWorkingCopy) {
        command.args = {QStringLiteral("show"), QStringLiteral("--format="),
                        QStringLiteral("--diff-merges=first-parent"), m_shownCommit, QStringLiteral("--"), path};
    } else if (first) {
        command.args = workingDiffArguments(true, path);
        kind = DiffKind::Staged;
    } else if (item->data(LetterRole).toChar() == QLatin1Char('?')) {
        // A file git does not know yet: compare it with "nothing" to show its whole content.
        command.args = {QStringLiteral("diff"), QStringLiteral("--no-index"), QStringLiteral("--"),
                        QStringLiteral("/dev/null"), path};
        exitOneIsFine = true; // with --no-index, exit code 1 only means "there are differences"
    } else {
        command.args = workingDiffArguments(false, path);
        // A file in conflict (U) is shown in a special three-way form that cannot be staged
        // block by block.
        if (item->data(LetterRole).toChar() != QLatin1Char('U'))
            kind = DiffKind::Unstaged;
    }
    m_queue->run(command, this, [this, key, kind, exitOneIsFine](const GitResult &result) {
        if (key != m_diffKey)
            return;
        m_diffKind = result.ok() ? kind : DiffKind::Other;
        m_diffRaw = result.out;
        if (result.ok() || (exitOneIsFine && result.exitCode == 1))
            setDiffText(QString::fromUtf8(result.out));
        else
            setDiffText(QString::fromUtf8(result.err));
    });
}

void RepoPage::setDiffText(const QString &text)
{
    // Skip git's technical header and start at the first changed block.
    QString shown = text;
    const qsizetype firstHunk = shown.indexOf(QLatin1String("\n@@"));
    if (shown.startsWith(QLatin1String("@@")))
        ;
    else if (firstHunk >= 0)
        shown = shown.mid(firstHunk + 1);

    QStringList lines = shown.split(QLatin1Char('\n'));
    const bool complete = lines.size() <= DiffLineLimit;
    if (!complete) {
        lines = lines.mid(0, DiffLineLimit);
        lines << tr("… the rest of this file's changes is not shown (more than %1 lines).").arg(DiffLineLimit);
    }
    // Block buttons only where the whole diff is on screen and git can apply a single block.
    QStringList actions;
    if (complete && hunkCount(m_diffRaw) > 0) {
        if (m_diffKind == DiffKind::Unstaged)
            actions = {tr("Stage block"), tr("Discard block")};
        else if (m_diffKind == DiffKind::Staged)
            actions = {tr("Unstage block")};
    }
    m_diff->setBlockActions(actions);
    m_diff->setPlainText(lines.join(QLatin1Char('\n')));

    m_diff->colourLines(); // green for added, red for removed, blue for block headers
}

// --- Changing the repository --------------------------------------------------------------------

void RepoPage::blockAction(int block, int action)
{
    const QByteArray patch = hunkPatch(m_diffRaw, block);
    if (patch.isEmpty() || m_diffKind == DiffKind::Other)
        return;
    // "git apply" reads the patch from its input ("-"). --cached changes what is staged and
    // leaves the file on disk alone; --reverse takes the block back out.
    QStringList args = {QStringLiteral("apply"), QStringLiteral("--whitespace=nowarn")};
    QString what;
    if (m_diffKind == DiffKind::Staged) {
        args << QStringLiteral("--cached") << QStringLiteral("--reverse");
        what = tr("Unstage block");
    } else if (action == 0) {
        args << QStringLiteral("--cached");
        what = tr("Stage block");
    } else {
        if (!confirm(tr("Discard block"),
                     tr("Throw away this block of changes in the file? This cannot be undone."),
                     tr("Discard")))
            return;
        args << QStringLiteral("--reverse");
        what = tr("Discard block");
    }
    args << QStringLiteral("-");
    // Forget which file is shown so the diff is read again after the change.
    runWrite(args, what, patch);
}

// "File history…" and "Blame…" for the one file that is selected in a file list.
void RepoPage::addFileHistoryActions(QMenu *menu, QListWidget *list)
{
    const QStringList paths = selectedPaths(list);
    const QString path = paths.value(0);
    const auto open = [this, path](FileHistoryView::Page page) {
        m_fileHistory->open(path, page);
        m_rightStack->setCurrentWidget(m_fileHistory);
    };
    QAction *history = menu->addAction(tr("File history…"), this, [open] { open(FileHistoryView::Page::History); });
    QAction *blame = menu->addAction(tr("Blame…"), this, [open] { open(FileHistoryView::Page::Blame); });
    blame->setToolTip(tr("Who last changed each line of this file"));
    // Both look at one file.
    history->setEnabled(paths.size() == 1);
    blame->setEnabled(paths.size() == 1);
}

void RepoPage::showDiffMenu(const QPoint &position)
{
    // The usual menu of a text view (Copy, Select All) with our entries on top.
    QMenu *menu = m_diff->createStandardContextMenu();
    QAction *top = menu->actions().value(0);

    // The lines in question: the selection, or without one the line under the mouse.
    QTextCursor cursor = m_diff->textCursor();
    if (!cursor.hasSelection())
        cursor = m_diff->cursorForPosition(position);
    const QTextDocument *document = m_diff->document();
    const int first = document->findBlock(cursor.selectionStart()).blockNumber();
    const QTextBlock lastBlock = document->findBlock(cursor.selectionEnd());
    int last = lastBlock.blockNumber();
    // A selection that ends right at the start of a line does not include that line.
    if (last > first && cursor.selectionEnd() == lastBlock.position())
        --last;

    // Only when the view shows git's output line for line can a line on screen be matched to
    // a line of the patch.
    const int shownLines = shownLineCount(m_diffRaw);
    const bool lineForLine = shownLines > 0 && m_diffKind != DiffKind::Other
                             && document->blockCount() == shownLines + (m_diffRaw.endsWith('\n') ? 1 : 0);
    const bool staged = m_diffKind == DiffKind::Staged;
    // Unstaging and discarding apply the patch backwards, which needs it built for that.
    const QByteArray forward = lineForLine && !staged ? linesPatch(m_diffRaw, first, last, false) : QByteArray();
    const QByteArray backward = lineForLine ? linesPatch(m_diffRaw, first, last, true) : QByteArray();
    const bool one = first == last;

    const auto add = [&](const QString &text, const QByteArray &patch, const QStringList &options, bool ask) {
        auto *action = new QAction(text, menu);
        action->setEnabled(!patch.isEmpty());
        connect(action, &QAction::triggered, this, [this, text, patch, options, ask] {
            if (ask && !confirm(text, tr("Throw away these changes in the file? This cannot be undone."), tr("Discard")))
                return;
            QStringList args = {QStringLiteral("apply"), QStringLiteral("--whitespace=nowarn")};
            args << options << QStringLiteral("-");
            runWrite(args, text, patch);
        });
        menu->insertAction(top, action);
    };
    if (staged) {
        add(one ? tr("Unstage this line") : tr("Unstage selected lines"), backward,
            {QStringLiteral("--cached"), QStringLiteral("--reverse")}, false);
    } else if (m_diffKind == DiffKind::Unstaged) {
        add(one ? tr("Stage this line") : tr("Stage selected lines"), forward, {QStringLiteral("--cached")}, false);
        add(one ? tr("Discard this line") : tr("Discard selected lines"), backward, {QStringLiteral("--reverse")}, true);
    }
    if (m_diffKind != DiffKind::Other)
        menu->insertSeparator(top);
    menu->exec(m_diff->viewport()->mapToGlobal(position));
    delete menu; // made with "new" by Qt, so it is ours to free
}

void RepoPage::runWrite(const QStringList &args, const QString &what, const QByteArray &stdinData)
{
    GitCommand command;
    command.args = args;
    command.workDir = m_path;
    command.write = true;
    command.stdinData = stdinData;

    m_statusText->setText(tr("%1…").arg(what));
    GitOperation *operation = m_queue->run(command);
    m_running = operation;
    m_cancel->setVisible(true);
    connect(operation, &GitOperation::progress, this,
            [this, what](const QString &line) { m_statusText->setText(what + QStringLiteral(": ") + line); });
    const bool isRebase = args.contains(QStringLiteral("rebase"));
    connect(operation, &GitOperation::finished, this, [this, what, isRebase](const GitResult &result) {
        m_cancel->setVisible(false);
        if (result.ok()) {
            m_statusText->setText(tr("%1: done").arg(what));
        } else if (result.cancelled) {
            m_statusText->setText(tr("%1: cancelled").arg(what));
        } else {
            m_statusText->setText(tr("%1: failed").arg(what));
            // Git writes some explanations, such as merge conflicts, to its normal output.
            const QString output = QString::fromUtf8(result.out).trimmed();
            QString error = QString::fromUtf8(result.err).trimmed();
            if (output.contains(QLatin1String("CONFLICT")) && isRebase) {
                m_statusText->setText(tr("%1: stopped on conflicts").arg(what));
                error = tr("The rebase stopped because some files were changed on both sides.\n\n"
                           "Double-click each file marked U under \"Unstaged files\" to resolve it in the conflict "
                           "editor, then press \"Continue rebase\". This can happen once per commit "
                           "being moved. Or press \"Abort rebase\" in the toolbar to go back.\n\n%1")
                            .arg(output.right(800));
            } else if (output.contains(QLatin1String("CONFLICT"))) {
                m_statusText->setText(tr("%1: stopped on conflicts").arg(what));
                error = tr("Git stopped because some files were changed on both sides.\n\n"
                           "Double-click each file marked U under \"Unstaged files\" to resolve it in the conflict "
                           "editor, then commit. Or press the Abort button in the toolbar to go "
                           "back.\n\n%1")
                            .arg(output.right(800));
            } else if (error.isEmpty()) {
                error = output;
            }
            QMessageBox::warning(this, what, error.isEmpty() ? tr("Git reported an error.") : error.right(1200));
        }
        refresh();
    });
}

bool RepoPage::canCommit() const
{
    // A merge whose conflicts are all resolved can be committed even when nothing else is staged.
    // Amending may change only the message, so it needs no staged files either.
    return m_status.conflicted == 0 && (m_status.staged > 0 || m_merging || m_amend->isChecked());
}

void RepoPage::updateCommitButton()
{
    if (rebasing())
        m_commitNow->setEnabled(m_status.conflicted == 0);
    else
        m_commitNow->setEnabled(canCommit() && !m_message->toPlainText().trimmed().isEmpty());
}

void RepoPage::stagePaths(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    // "--" ends the options, so a file name can never be read as a git option.
    runWrite(QStringList{QStringLiteral("add"), QStringLiteral("-A"), QStringLiteral("--")} + paths, tr("Stage"));
}

void RepoPage::takeConflictSide(bool mine, const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    // Git names the two sides "ours" (where it stood) and "theirs" (what is brought in). In a
    // rebase git stands on the other branch and brings in your commits, so there your own work
    // is "theirs".
    const bool ours = rebasing() ? !mine : mine;
    GitCommand take;
    take.workDir = m_path;
    take.write = true;
    take.args = takeConflictSideArguments(ours, paths);
    m_queue->run(take, this, [this, paths](const GitResult &result) {
        if (!result.ok()) {
            // Happens when one side deleted the file: there is no version to take.
            QMessageBox::warning(this, tr("Resolve conflict"),
                                 tr("Git could not take that version:\n\n%1").arg(QString::fromUtf8(result.err).trimmed().right(800)));
            refresh();
            return;
        }
        stagePaths(paths); // marks the files resolved
    });
}

void RepoPage::openConflictEditor(const QString &path)
{
    QString problem;
    if (m_conflictEditor->open(m_path, path, !rebasing(), m_status.branch, &problem))
        m_rightStack->setCurrentWidget(m_conflictEditor);
    else
        QMessageBox::information(this, tr("Resolve conflicts"), problem);
}

void RepoPage::unstagePaths(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    runWrite(QStringList{QStringLiteral("reset"), QStringLiteral("-q"), QStringLiteral("--")} + paths,
             tr("Unstage"));
}

void RepoPage::commit()
{
    if (rebasing()) {
        runWrite(rebaseContinueArguments(), tr("Continue rebase"));
        return;
    }
    const QString message = m_message->toPlainText().trimmed();
    if (message.isEmpty() || !canCommit())
        return;
    const bool amend = m_amend->isChecked();
    // A commit that is already on the server should not be rewritten without a warning.
    if (amend && !m_status.upstream.isEmpty() && m_status.ahead == 0
        && !confirm(tr("Amend last commit"),
                    tr("The last commit seems to be pushed already. If you change it, the next push will be "
                       "refused and others who pulled it will have trouble."),
                    tr("Amend anyway")))
        return;
    // The message goes to git through its input, so any characters are safe.
    GitCommand command;
    command.args = {QStringLiteral("commit"), QStringLiteral("-F"), QStringLiteral("-")};
    if (amend)
        command.args << QStringLiteral("--amend");
    command.workDir = m_path;
    command.write = true;
    command.stdinData = message.toUtf8();

    m_statusText->setText(tr("Commit…"));
    m_commitNow->setEnabled(false);
    m_queue->run(command, this, [this](const GitResult &result) {
        if (result.ok()) {
            m_amendMessage.clear();
            m_amend->setChecked(false);
            m_message->clear();
            m_statusText->setText(tr("Commit: done"));
            m_selectedCommit.clear();
        } else {
            m_statusText->setText(tr("Commit: failed"));
            const QString error = QString::fromUtf8(result.err + result.out).trimmed();
            QMessageBox::warning(this, tr("Commit"), error.right(1200));
        }
        refresh();
    });
}

void RepoPage::push()
{
    if (m_status.detached()) {
        QMessageBox::information(this, tr("Push"), tr("Switch to a branch first; a detached commit cannot be pushed."));
        return;
    }
    QStringList args{QStringLiteral("push"), QStringLiteral("--progress")};
    if (m_status.upstream.isEmpty()) {
        // First push of this branch: tell git where it goes and remember that for next time.
        if (m_remotes.isEmpty()) {
            QMessageBox::information(this, tr("Push"), tr("This repository has no remote to push to yet."));
            return;
        }
        const QString remote = m_remotes.contains(QStringLiteral("origin")) ? QStringLiteral("origin")
                                                                            : m_remotes.first();
        args << QStringLiteral("--set-upstream") << remote << m_status.branch;
    }
    runWrite(args, tr("Push"));
}

void RepoPage::createBranch(const QString &startCommit)
{
    bool accepted = false;
    const QString name =
        QInputDialog::getText(this, tr("New branch"),
                              startCommit.isEmpty() ? tr("Branch name")
                                                    : tr("Name of the branch starting at commit %1").arg(startCommit.left(7)),
                              QLineEdit::Normal, QString(), &accepted)
            .trimmed();
    if (!accepted || name.isEmpty())
        return;
    QStringList args{QStringLiteral("switch"), QStringLiteral("-c"), name};
    if (!startCommit.isEmpty())
        args << startCommit;
    runWrite(args, tr("New branch"));
}

void RepoPage::amendToggled(bool on)
{
    updateCommitButton();
    m_commitNow->setText(on ? tr("Amend") : tr("Commit"));
    if (!on) {
        // Take the loaded message away again, unless the user has edited it.
        if (!m_amendMessage.isEmpty() && m_message->toPlainText() == m_amendMessage)
            m_message->clear();
        m_amendMessage.clear();
        return;
    }
    if (!m_message->toPlainText().trimmed().isEmpty())
        return; // keep what the user already typed
    GitCommand last;
    last.workDir = m_path;
    last.args = {QStringLiteral("log"), QStringLiteral("-1"), QStringLiteral("--format=%B")};
    m_queue->run(last, this, [this](const GitResult &result) {
        if (!result.ok() || !m_amend->isChecked() || !m_message->toPlainText().trimmed().isEmpty())
            return;
        m_amendMessage = QString::fromUtf8(result.out).trimmed();
        m_message->setPlainText(m_amendMessage);
    });
}

void RepoPage::showHistoryMenu(const QPoint &position)
{
    const QModelIndex index = m_history->indexAt(position);
    const Commit *found = index.isValid() ? m_model->commitAt(index.row()) : nullptr;
    if (!found)
        return; // the "Uncommitted changes" row or empty space
    const Commit commit = *found; // a copy: the table may be reloaded while the menu is open
    const QString shortId = commit.id.left(7);
    const QString branch = m_status.detached() ? tr("the current commit") : m_status.branch;

    QMenu menu(this);
    // These change the current branch, which is not possible in the middle of a merge.
    QAction *pick = menu.addAction(tr("Cherry-pick onto %1").arg(branch));
    QAction *revert = menu.addAction(tr("Revert this commit"));
    QMenu *resetMenu = menu.addMenu(tr("Reset %1 to this commit").arg(branch));
    QAction *soft = resetMenu->addAction(tr("Soft: keep all changes staged"));
    QAction *mixed = resetMenu->addAction(tr("Mixed: keep all changes in the files"));
    QAction *hard = resetMenu->addAction(tr("Hard: throw all changes away"));
    for (QAction *action : {pick, revert})
        action->setEnabled(!m_merging);
    resetMenu->setEnabled(!m_merging && !m_status.detached());
    QAction *rebaseHere = menu.addAction(tr("Rebase %1 onto this commit").arg(branch));
    rebaseHere->setEnabled(!m_merging && !m_status.detached());
    QAction *interactive = menu.addAction(tr("Rebase interactively from here…"));
    interactive->setToolTip(tr("Reorder, reword, join or drop this commit and the ones after it"));
    interactive->setEnabled(!m_merging && !m_status.detached());
    menu.addSeparator();
    QAction *newBranch = menu.addAction(tr("New branch here…"));
    QAction *newTag = menu.addAction(tr("New tag here…"));
    menu.addSeparator();
    QAction *copy = menu.addAction(tr("Copy commit id"));

    const QAction *chosen = menu.exec(m_history->viewport()->mapToGlobal(position));
    if (!chosen)
        return;
    if (chosen == pick) {
        runWrite(cherryPickArguments(commit), tr("Cherry-pick %1").arg(shortId));
    } else if (chosen == revert) {
        runWrite(revertArguments(commit), tr("Revert %1").arg(shortId));
    } else if (chosen == soft) {
        runWrite(resetArguments(ResetMode::Soft, commit.id), tr("Reset to %1").arg(shortId));
    } else if (chosen == mixed) {
        runWrite(resetArguments(ResetMode::Mixed, commit.id), tr("Reset to %1").arg(shortId));
    } else if (chosen == hard) {
        if (confirm(tr("Reset %1").arg(branch),
                    tr("Move %1 to commit %2 and throw away every change after it, including all "
                       "uncommitted changes? This cannot be undone.").arg(branch, shortId),
                    tr("Reset and discard")))
            runWrite(resetArguments(ResetMode::Hard, commit.id), tr("Reset to %1").arg(shortId));
    } else if (chosen == interactive) {
        planInteractiveRebase(commit);
    } else if (chosen == rebaseHere) {
        rebase(commit.id);
    } else if (chosen == newBranch) {
        createBranch(commit.id);
    } else if (chosen == newTag) {
        createTag(commit.id);
    } else if (chosen == copy) {
        QGuiApplication::clipboard()->setText(commit.id);
    }
}

void RepoPage::checkout(const QString &branch)
{
    if (branch == m_status.branch)
        return;
    // A double-click is easy to do by accident, so ask first.
    QString text = m_status.detached() ? tr("Switch to %1?").arg(branch)
                                       : tr("Switch from %1 to %2?").arg(m_status.branch, branch);
    const int changed = m_status.staged + m_status.unstaged + m_status.conflicted;
    if (changed > 0) {
        text += QStringLiteral("\n\n")
                + tr("You have uncommitted changes. They come along to %1; if they do not fit there, git "
                     "refuses and nothing changes.").arg(branch);
    }
    if (ask(tr("Switch branch"), text, tr("Switch")))
        runWrite({QStringLiteral("switch"), branch}, tr("Switch to %1").arg(branch));
}

bool RepoPage::ask(const QString &title, const QString &text, const QString &actionLabel)
{
    QMessageBox box(QMessageBox::Question, title, text, QMessageBox::Cancel, this);
    QPushButton *action = box.addButton(actionLabel, QMessageBox::AcceptRole);
    box.setDefaultButton(action); // nothing is lost here, so Enter may confirm
    box.exec();
    return box.clickedButton() == action;
}

bool RepoPage::confirm(const QString &title, const QString &text, const QString &actionLabel)
{
    QMessageBox box(QMessageBox::Warning, title, text, QMessageBox::Cancel, this);
    QPushButton *action = box.addButton(actionLabel, QMessageBox::DestructiveRole);
    box.setDefaultButton(QMessageBox::Cancel); // Enter must never destroy work by accident
    box.exec();
    return box.clickedButton() == action;
}

void RepoPage::discard()
{
    // Works on the files selected under "Unstaged files"; with nothing selected, on all of them.
    QList<QListWidgetItem *> items = m_showingWorkingCopy ? m_secondList->selectedItems()
                                                          : QList<QListWidgetItem *>();
    const bool everything = items.isEmpty();
    QStringList tracked, untracked;
    if (everything) {
        for (const StatusEntry &file : std::as_const(m_status.files)) {
            if (file.work == QLatin1Char('?'))
                untracked << file.path;
            else if (file.unstaged() && file.work != QLatin1Char('U')) // conflicts: use "Abort merge"
                tracked << file.path;
        }
    } else {
        for (const QListWidgetItem *item : std::as_const(items)) {
            const QString path = item->data(NameRole).toString();
            const QChar letter = item->data(LetterRole).toChar();
            if (letter != QLatin1Char('U'))
                (letter == QLatin1Char('?') ? untracked : tracked) << path;
        }
    }
    if (tracked.isEmpty() && untracked.isEmpty())
        return;

    QString text = everything ? tr("Discard ALL unstaged changes in this repository?")
                              : tr("Discard the changes in the %n selected file(s)?", nullptr,
                                   static_cast<int>(tracked.size() + untracked.size()));
    if (!untracked.isEmpty())
        text += QLatin1Char('\n') + tr("%n new file(s) will be deleted from disk.", nullptr,
                                       static_cast<int>(untracked.size()));
    text += QStringLiteral("\n\n") + tr("This cannot be undone.");
    if (!confirm(tr("Discard changes"), text, tr("Discard")))
        return;

    if (!tracked.isEmpty()) {
        runWrite(QStringList{QStringLiteral("restore"), QStringLiteral("--worktree"), QStringLiteral("--")}
                     + tracked,
                 tr("Discard"));
    }
    if (!untracked.isEmpty()) {
        runWrite(QStringList{QStringLiteral("clean"), QStringLiteral("-f"), QStringLiteral("-d"),
                             QStringLiteral("--")}
                     + untracked,
                 tr("Discard"));
    }
}

void RepoPage::stash()
{
    bool accepted = false;
    const QString note = QInputDialog::getText(this, tr("Stash changes"),
                                               tr("All changes, including new files, are put aside and the "
                                                  "folder becomes clean.\nNote (optional):"),
                                               QLineEdit::Normal, QString(), &accepted)
                             .trimmed();
    if (!accepted)
        return;
    QStringList args{QStringLiteral("stash"), QStringLiteral("push"), QStringLiteral("--include-untracked")};
    if (!note.isEmpty())
        args << QStringLiteral("-m") << note;
    runWrite(args, tr("Stash"));
}

void RepoPage::merge(const QString &branch)
{
    if (m_merging) {
        // The same button aborts whichever of merge, cherry-pick or revert is waiting.
        const QString title = tr("Abort %1").arg(m_pendingCommand);
        if (confirm(title, tr("Stop the %1 and go back to how the branch was before it started?").arg(m_pendingCommand),
                    title))
            runWrite({m_pendingCommand, QStringLiteral("--abort")}, title);
        return;
    }

    QString chosen = branch;
    if (chosen.isEmpty()) {
        QStringList choices;
        for (const QString &name : m_localBranches + m_remoteBranches) {
            if (name != m_status.branch)
                choices << name;
        }
        if (choices.isEmpty()) {
            QMessageBox::information(this, tr("Merge"), tr("There is no other branch to merge."));
            return;
        }
        bool accepted = false;
        chosen = QInputDialog::getItem(this, tr("Merge"),
                                       tr("Merge this branch into %1:").arg(m_status.branch), choices, 0, false,
                                       &accepted);
        if (!accepted)
            return;
    }
    if (!ask(tr("Merge"),
             tr("Merge %1 into %2?\n\n%2 gets the commits of %1. %1 itself does not change.").arg(chosen, m_status.branch),
             tr("Merge")))
        return;
    // "--no-edit" keeps git from opening a text editor for the merge message.
    runWrite({QStringLiteral("merge"), QStringLiteral("--no-edit"), chosen}, tr("Merge %1").arg(chosen));
}

void RepoPage::rebase(const QString &onto)
{
    // A commit id is long; show only its start. Branch names are shown whole.
    const bool isId = onto.size() == 40 && !m_localBranches.contains(onto);
    const QString target = isId ? onto.left(7) : onto;
    QString text = tr("Move the commits that only %1 has on top of %2?\n\nThe commits are written again and "
                      "get new ids.").arg(m_status.branch, target);
    if (!m_status.upstream.isEmpty())
        text += tr(" This branch is already on the server, so after the rebase a normal push will be refused.");
    if (confirm(tr("Rebase"), text, tr("Rebase")))
        runWrite(rebaseArguments(onto), tr("Rebase onto %1").arg(target));
}

void RepoPage::planInteractiveRebase(const Commit &first)
{
    if (m_status.staged + m_status.unstaged + m_status.conflicted > 0) {
        QMessageBox::information(this, tr("Interactive rebase"),
                                 tr("Commit or stash your changes first. A rebase needs a clean working copy."));
        return;
    }
    const bool root = first.parents.isEmpty();
    const QString firstId = first.id;
    // Two reads: the list of commits, then their whole messages.
    GitCommand list;
    list.workDir = m_path;
    list.args = rebaseCandidatesArguments(firstId, root);
    m_queue->run(list, this, [this, firstId, root](const GitResult &listResult) {
        const QList<Commit> commits = parseLog(listResult.out);
        // Without merges in between, the oldest commit listed is the one that was clicked. If
        // not, the commit lies on another branch.
        if (!listResult.ok() || commits.isEmpty() || commits.first().id != firstId) {
            QMessageBox::information(this, tr("Interactive rebase"),
                                     tr("This commit is not on the current branch, so there is nothing to rewrite "
                                        "from here."));
            return;
        }
        for (const Commit &commit : commits) {
            if (commit.parents.size() > 1) {
                QMessageBox::information(this, tr("Interactive rebase"),
                                         tr("There is a merge commit (%1) between here and the top of the branch. "
                                            "Rewriting across merges is not supported yet; start from a commit "
                                            "after the merge.").arg(commit.id.left(7)));
                return;
            }
        }
        GitCommand messages;
        messages.workDir = m_path;
        messages.args = rebaseMessagesArguments(firstId, root);
        m_queue->run(messages, this, [this, firstId, root, commits](const GitResult &messageResult) {
            const QHash<QString, QString> texts = parseMessages(messageResult.out);
            QList<RebaseStep> steps;
            for (const Commit &commit : commits) {
                RebaseStep step;
                step.id = commit.id;
                step.subject = commit.subject;
                step.author = commit.author;
                step.message = texts.value(commit.id, commit.subject);
                steps.append(step);
            }
            m_planFirst = firstId;
            m_planRoot = root;
            // "ahead" counts the commits not yet on the server; a longer plan reaches pushed ones.
            const bool pushed = !m_status.upstream.isEmpty() && commits.size() > m_status.ahead;
            m_rebasePlan->setPlan(steps, m_status.branch, pushed);
            m_rightStack->setCurrentWidget(m_rebasePlan);
        });
    });
}

void RepoPage::startInteractiveRebase()
{
    const QList<RebaseStep> steps = m_rebasePlan->steps();
    if (planProblem(steps) != PlanProblem::None)
        return;
    // The instruction list and the new messages are saved inside the repository's own .git
    // folder: git reads them while it works, also after a stop on conflicts.
    GitCommand where;
    where.workDir = m_path;
    where.args = {QStringLiteral("rev-parse"), QStringLiteral("--absolute-git-dir")};
    m_queue->run(where, this, [this, steps](const GitResult &result) {
        const QString folder = QDir(QString::fromUtf8(result.out).trimmed()).absoluteFilePath(QStringLiteral("vetka-rebase"));
        QDir(folder).removeRecursively(); // leftovers of an earlier rebase
        const RebaseScript script = buildRebaseScript(steps, folder);
        const QString todoFile = folder + QStringLiteral("/todo");
        bool saved = result.ok() && QDir().mkpath(folder);
        const auto save = [&saved](const QString &path, const QByteArray &bytes) {
            QFile file(path);
            saved = saved && file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size();
        };
        save(todoFile, script.todo);
        for (int i = 0; i < script.messages.size(); ++i)
            save(rebaseMessageFile(folder, i), script.messages.at(i));
        if (!saved) {
            QMessageBox::warning(this, tr("Interactive rebase"), tr("Could not save the plan in %1.").arg(folder));
            return;
        }
        m_rightStack->setCurrentIndex(0);
        m_selectedCommit.clear();
        runWrite(interactiveRebaseArguments(m_planFirst, m_planRoot, todoFile), tr("Interactive rebase"));
    });
}

void RepoPage::createTag(const QString &commit)
{
    // The tag goes on the given commit, else on the one selected in the history, else on the
    // current commit.
    const QString target = !commit.isEmpty() ? commit : m_showingWorkingCopy ? QString() : m_shownCommit;
    bool accepted = false;
    const QString name = QInputDialog::getText(this, tr("New tag"),
                                               target.isEmpty() ? tr("Tag name for the current commit")
                                                                : tr("Tag name for commit %1").arg(target.left(7)),
                                               QLineEdit::Normal, QString(), &accepted)
                             .trimmed();
    if (!accepted || name.isEmpty())
        return;
    QStringList args{QStringLiteral("tag"), QStringLiteral("--"), name};
    if (!target.isEmpty())
        args << target;
    runWrite(args, tr("Tag"));
}

void RepoPage::chooseAuthor()
{
    AuthorDialog dialog(m_authorSettings, QFileInfo(m_path).fileName(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    saveAuthor(saveAuthorArguments(dialog.perRepository(), dialog.author()));
}

// Runs the git commands one after another: each next one starts when the previous has ended.
void RepoPage::openGitFlow()
{
    GitCommand command;
    command.args = flowSettingsArguments();
    command.workDir = m_path;
    // git answers with an error when no git-flow setting exists yet; that just means "not set up".
    m_queue->run(command, this, [this](const GitResult &result) {
        GitFlowDialog::State state;
        state.settings = parseFlowSettings(QString::fromUtf8(result.out));
        state.localBranches = m_localBranches;
        state.currentBranch = m_status.branch;
        state.uncommittedChanges = m_merging || m_status.staged + m_status.unstaged + m_status.conflicted > 0;
        state.hasOrigin = m_remotes.contains(QStringLiteral("origin"));
        GitFlowDialog dialog(state, this);
        if (dialog.exec() != QDialog::Accepted)
            return;
        const GitFlowDialog::Request request = dialog.request();
        switch (request.type) {
        case GitFlowDialog::Request::Setup:
            // Back to the window afterwards, so the user can go on to start something.
            runFlow(setupSteps(request.settings, m_localBranches), tr("Git-flow setup"), [this] { openGitFlow(); });
            break;
        case GitFlowDialog::Request::Start:
            runFlow(startSteps(state.settings, request.kind, request.name), tr("Git-flow start"));
            break;
        case GitFlowDialog::Request::Finish:
            runFlow(finishSteps(state.settings, request.branch, request.options), tr("Git-flow finish"));
            break;
        case GitFlowDialog::Request::None:
            break;
        }
    });
}

void RepoPage::runFlow(QList<FlowStep> steps, const QString &title, std::function<void()> then)
{
    if (steps.isEmpty()) {
        m_statusText->setText(tr("%1: done").arg(title));
        m_cancel->setVisible(false);
        refresh();
        if (then)
            then();
        return;
    }
    const FlowStep step = steps.takeFirst();
    GitCommand command;
    command.args = step.args;
    command.workDir = m_path;
    command.write = true;
    m_statusText->setText(tr("%1…").arg(step.what));
    GitOperation *operation = m_queue->run(command);
    m_running = operation;
    m_cancel->setVisible(true);
    connect(operation, &GitOperation::progress, this,
            [this, step](const QString &line) { m_statusText->setText(step.what + QStringLiteral(": ") + line); });
    connect(operation, &GitOperation::finished, this, [this, steps, step, title, then](const GitResult &result) {
        if (result.ok() || (step.mayBeDoneAlready && !result.cancelled)) {
            runFlow(steps, title, then);
            return;
        }
        m_cancel->setVisible(false);
        refresh();
        if (result.cancelled) {
            m_statusText->setText(tr("%1: cancelled").arg(title));
            return;
        }
        m_statusText->setText(tr("%1: stopped").arg(title));
        const QString output = QString::fromUtf8(result.out).trimmed();
        QString error = QString::fromUtf8(result.err).trimmed();
        if (error.isEmpty())
            error = output;
        QString text = tr("Stopped at this step: %1.\n\n%2").arg(step.what, error.right(1000));
        if (output.contains(QLatin1String("CONFLICT"))) {
            text = tr("Stopped at this step: %1.\n\nSome files were changed on both sides. Double-click each file "
                      "marked U under \"Unstaged files\" to resolve it, then commit. After that open Git-flow and "
                      "press Finish again; the steps already done are skipped.\n\n%2")
                       .arg(step.what, output.right(800));
        }
        QMessageBox::warning(this, title, text);
    });
}

// --- Pull requests -----------------------------------------------------------------------------

// What findPullSource found. The header only mentions its name.
struct PullSourceResult
{
    PullRequestsView::Source source;
};

QTreeWidgetItem *RepoPage::viewItem() const
{
    if (m_pulls && m_rightStack->currentWidget() == m_pulls)
        return m_pullsItem;
    return m_mode == Mode::FileStatus ? m_fileStatusItem : m_mode == Mode::Search ? m_searchItem : m_historyItem;
}

void RepoPage::findPullSource(std::function<void(const PullSourceResult &)> callback)
{
    GitCommand command;
    command.args = {QStringLiteral("remote"), QStringLiteral("get-url"), QStringLiteral("origin")};
    command.workDir = m_path;
    m_queue->run(command, this, [this, callback](const GitResult &result) {
        PullSourceResult found;
        PullRequestsView::Source &source = found.source;
        const QString url = QString::fromUtf8(result.out).trimmed();
        source.project = parseRemoteUrl(url);
        if (!result.ok() || url.isEmpty()) {
            source.problem = tr("This repository has no remote named origin, so there is no host to ask for pull requests.");
        } else if (!source.project.valid()) {
            source.problem = tr("The address of origin (%1) does not look like a project on a hosting service.").arg(url);
        } else {
            // The account for this host; with several, the one that owns the project.
            QList<Account> matching;
            const QList<Account> known = m_accounts->accounts();
            for (const Account &account : known) {
                if (account.host == source.project.host)
                    matching.append(account);
            }
            const QString host = QUrl(source.project.host).host();
            if (matching.isEmpty()) {
                source.problem = tr("No account for %1 is set up yet.\n\nAdd it in Settings under Accounts, with a "
                                    "token that may read and write the repository. Pull requests work with GitHub so far.")
                                     .arg(host);
                source.offerSettings = true;
            } else {
                source.account = matching.first();
                for (const Account &account : std::as_const(matching)) {
                    if (account.username.compare(source.project.owner, Qt::CaseInsensitive) == 0)
                        source.account = account;
                }
                if (!pulls::supported(source.account.kind)) {
                    source.problem = tr("Pull requests work with GitHub so far. GitLab and Bitbucket will follow.");
                } else {
                    source.token = GitCredentials(m_queue->context().gitPath).token(source.account);
                    if (source.token.isEmpty()) {
                        source.problem = tr("The token of %1 was not found in the password store.\n\nAdd the account "
                                            "again in Settings under Accounts.")
                                             .arg(source.account.label());
                        source.offerSettings = true;
                    }
                }
            }
        }
        callback(found);
    });
}

void RepoPage::showPullRequests()
{
    m_rightStack->setCurrentWidget(m_pulls);
    m_sidebar->setCurrentItem(viewItem());
    findPullSource([this](const PullSourceResult &found) {
        m_pullProject = found.source.project.fullName();
        m_pulls->setSource(found.source);
    });
}

void RepoPage::newPullRequest()
{
    findPullSource([this](const PullSourceResult &found) {
        const PullRequestsView::Source source = found.source;
        if (!source.problem.isEmpty()) {
            // The page explains what is missing.
            showPullRequests();
            return;
        }
        NewPullRequestDialog::State state;
        state.where = tr("%1 · signed in as %2").arg(source.project.label(), source.account.username);
        state.repositoryPath = m_path;
        state.localBranches = m_localBranches;
        for (const QString &branch : std::as_const(m_remoteBranches)) {
            if (branch.startsWith(QLatin1String("origin/")))
                state.remoteBranches << branch.mid(7);
        }
        state.currentBranch = m_status.branch;
        NewPullRequestDialog dialog(state, m_queue, this);
        if (dialog.exec() != QDialog::Accepted)
            return;
        const NewPullRequest request = dialog.request();
        const bool browser = dialog.openInBrowser();

        // Asks the host; runs after the push, or right away when nothing needs pushing.
        const auto create = [this, source, request, browser] {
            m_statusText->setText(tr("Creating the pull request…"));
            // The client belongs to this page and removes itself when the answer is in.
            auto *client = new HostingClient(this);
            client->createPull(source.account, source.token, source.project, request,
                               [this, client, browser](bool ok, const PullRequest &pull, const QString &error) {
                client->deleteLater();
                if (!ok) {
                    m_statusText->setText(tr("Pull request: failed"));
                    QMessageBox::warning(this, tr("New pull request"),
                                         tr("The pull request was not created.\n\n%1").arg(error));
                    return;
                }
                m_statusText->setText(tr("Pull request #%1 created.").arg(pull.number));
                if (browser && !pull.webUrl.isEmpty())
                    QDesktopServices::openUrl(QUrl(pull.webUrl));
                m_rightStack->setCurrentWidget(m_pulls);
                m_sidebar->setCurrentItem(viewItem());
                m_pulls->showCreated(pull.number);
            });
        };
        if (dialog.needsPush()) {
            runFlow({FlowStep{{QStringLiteral("push"), QStringLiteral("--progress"), QStringLiteral("--set-upstream"),
                               QStringLiteral("origin"), request.sourceBranch},
                              tr("Pushing %1").arg(request.sourceBranch), false}},
                    tr("New pull request"), create);
        } else {
            create();
        }
    });
}

void RepoPage::checkoutPullRequest(const PullRequest &pull)
{
    if (m_localBranches.contains(pull.sourceBranch) && pull.sourceBranch == m_status.branch) {
        m_statusText->setText(tr("You are on %1 already.").arg(pull.sourceBranch));
        return;
    }
    QList<FlowStep> steps;
    const bool foreign = !pull.sourceProject.isEmpty() && pull.sourceProject != m_pullProject;
    if (foreign) {
        // The branch lives in someone else's copy of the project. GitHub offers every pull
        // request under "pull/<number>/head"; that becomes a local branch "pr-<number>".
        const QString local = QStringLiteral("pr-%1").arg(pull.number);
        if (m_status.branch == local) {
            steps << FlowStep{{QStringLiteral("pull"), QStringLiteral("--ff-only"), QStringLiteral("origin"),
                               QStringLiteral("pull/%1/head").arg(pull.number)},
                              tr("Updating %1").arg(local), false};
        } else {
            steps << FlowStep{{QStringLiteral("fetch"), QStringLiteral("origin"),
                               QStringLiteral("+pull/%1/head:%2").arg(pull.number).arg(local)},
                              tr("Downloading pull request #%1").arg(pull.number), false};
            steps << FlowStep{{QStringLiteral("switch"), local}, tr("Switching to %1").arg(local), false};
        }
    } else {
        // "git switch" creates the local branch from origin's when it does not exist here yet.
        steps << FlowStep{{QStringLiteral("fetch"), QStringLiteral("origin"), pull.sourceBranch},
                          tr("Downloading %1").arg(pull.sourceBranch), false};
        steps << FlowStep{{QStringLiteral("switch"), pull.sourceBranch}, tr("Switching to %1").arg(pull.sourceBranch), false};
    }
    runFlow(steps, tr("Check out pull request"));
}

void RepoPage::showPullRequestCommits(const PullRequest &pull)
{
    // The "Show" list above the graph knows the branches; prefer the host's copy of the branch.
    int index = m_historyBranch->findData(QStringLiteral("refs/remotes/origin/") + pull.sourceBranch);
    if (index < 0)
        index = m_historyBranch->findData(QStringLiteral("refs/heads/") + pull.sourceBranch);
    if (index < 0) {
        QMessageBox::information(this, tr("Pull requests"),
                                 tr("The branch %1 is not downloaded yet. Press Fetch and try again.").arg(pull.sourceBranch));
        return;
    }
    m_historyBranch->setCurrentIndex(index);
    m_selectedCommit = pull.headCommit;
    setMode(Mode::History);
    loadHistory();
}

void RepoPage::saveAuthor(QList<QStringList> commands)
{
    if (commands.isEmpty()) {
        m_statusText->setText(tr("Commit author saved."));
        refresh();
        return;
    }
    GitCommand command;
    command.args = commands.takeFirst();
    command.workDir = m_path;
    command.write = true;
    const QStringList args = command.args;
    m_queue->run(command, this, [this, commands, args](const GitResult &result) {
        if (!result.ok() && !mayFail(args)) {
            QMessageBox::warning(this, tr("Commit author"),
                                 tr("Could not save the author.\n\n%1").arg(QString::fromUtf8(result.err).trimmed()));
            refresh();
            return;
        }
        saveAuthor(commands);
    });
}

void RepoPage::useAccount(const QString &host, const QString &username)
{
    // Stored in this repository's own git settings as "credential.<host>.username".
    const QString key = QStringLiteral("credential.%1.username").arg(host);
    GitCommand command;
    command.workDir = m_path;
    command.write = true;
    if (username.isEmpty())
        command.args = {QStringLiteral("config"), QStringLiteral("--local"), QStringLiteral("--unset-all"), key};
    else
        command.args = {QStringLiteral("config"), QStringLiteral("--local"), key, username};
    m_queue->run(command, this, [this, host, username](const GitResult &result) {
        // Clearing a setting that was never made is not an error worth showing.
        if (username.isEmpty())
            m_statusText->setText(tr("This repository no longer has a fixed account for %1.").arg(QUrl(host).host()));
        else if (result.ok())
            m_statusText->setText(tr("This repository now signs in as %1 at %2.").arg(username, QUrl(host).host()));
        else
            m_statusText->setText(tr("Could not save the account choice."));
    });
}

void RepoPage::showSidebarMenu(const QPoint &position)
{
    QTreeWidgetItem *item = m_sidebar->itemAt(position);
    if (!item)
        return;
    const QString name = item->data(0, NameRole).toString();
    QMenu menu(this);
    switch (item->data(0, KindRole).toInt()) {
    case SideBranch:
        if (name != m_status.branch) {
            menu.addAction(tr("Switch to %1").arg(name), this, [this, name] { checkout(name); });
            menu.addAction(tr("Merge %1 into %2").arg(name, m_status.branch), this, [this, name] { merge(name); });
            menu.addAction(tr("Rebase %1 onto %2").arg(m_status.branch, name), this, [this, name] { rebase(name); })
                ->setEnabled(!m_merging && !m_status.detached());
            menu.addSeparator();
            menu.addAction(tr("Delete %1…").arg(name), this, [this, name] {
                // "-d" refuses to delete a branch whose commits are not merged anywhere.
                if (confirm(tr("Delete branch"), tr("Delete the branch %1?").arg(name), tr("Delete")))
                    runWrite({QStringLiteral("branch"), QStringLiteral("-d"), QStringLiteral("--"), name},
                             tr("Delete branch"));
            });
        }
        break;
    case SideRemote: {
        // Which account git signs in with when it talks to this repository's hosts.
        QMenu *accounts = menu.addMenu(tr("Sign in as"));
        const QList<Account> known = m_accounts->accounts();
        for (const Account &account : known) {
            accounts->addAction(account.label(), this,
                                [this, account] { useAccount(account.host, account.username); });
        }
        if (known.isEmpty())
            accounts->addAction(tr("No accounts yet. Add one in Settings."))->setEnabled(false);
        accounts->addSeparator();
        accounts->addAction(tr("No fixed account"), this, [this, known] {
            for (const Account &account : known)
                useAccount(account.host, QString());
        });
        break;
    }
    case SideRemoteBranch:
        menu.addAction(tr("Merge %1 into %2").arg(name, m_status.branch), this, [this, name] { merge(name); });
        menu.addAction(tr("Rebase %1 onto %2").arg(m_status.branch, name), this, [this, name] { rebase(name); })
            ->setEnabled(!m_merging && !m_status.detached());
        break;
    case SideTag:
        menu.addAction(tr("Delete tag %1…").arg(name), this, [this, name] {
            if (confirm(tr("Delete tag"), tr("Delete the tag %1?").arg(name), tr("Delete")))
                runWrite({QStringLiteral("tag"), QStringLiteral("-d"), QStringLiteral("--"), name}, tr("Delete tag"));
        });
        break;
    case SideStash: {
        // A row reads "stash@{0}: note"; git wants the part before the colon.
        const QString ref = name.section(QLatin1Char(':'), 0, 0);
        menu.addAction(tr("Apply and keep"), this,
                       [this, ref] { runWrite({QStringLiteral("stash"), QStringLiteral("apply"), ref}, tr("Apply stash")); });
        menu.addAction(tr("Apply and remove"), this,
                       [this, ref] { runWrite({QStringLiteral("stash"), QStringLiteral("pop"), ref}, tr("Apply stash")); });
        menu.addSeparator();
        menu.addAction(tr("Delete stash…"), this, [this, ref, name] {
            if (confirm(tr("Delete stash"), tr("Delete %1? Its changes are lost.").arg(name), tr("Delete")))
                runWrite({QStringLiteral("stash"), QStringLiteral("drop"), ref}, tr("Delete stash"));
        });
        break;
    }
    default:
        break;
    }
    if (!menu.isEmpty())
        menu.exec(m_sidebar->viewport()->mapToGlobal(position));
}

void RepoPage::sidebarClicked(QTreeWidgetItem *item)
{
    switch (item->data(0, KindRole).toInt()) {
    case SideFileStatus:
        setMode(Mode::FileStatus);
        break;
    case SideHistory:
        setMode(Mode::History);
        break;
    case SideSearch:
        setMode(Mode::Search);
        break;
    case SidePullRequests:
        showPullRequests();
        break;
    case SideFolder:
    case SideHeader: {
        // A click on a heading folds or unfolds its section. The highlighted row stays the
        // view that is open, as a heading itself cannot be selected.
        m_sidebar->setCurrentItem(viewItem());
        // Sections are remembered by their title, folders by their full path.
        const bool folder = item->data(0, KindRole).toInt() == SideFolder;
        const QString key = item->data(0, folder ? NameRole : TitleRole).toString();
        if (key.isEmpty() || !m_sideFilter->text().trimmed().isEmpty())
            break;
        if (!m_collapsedSections.remove(key))
            m_collapsedSections.insert(key);
        QSettings().setValue(QStringLiteral("sidebar/collapsed"), QStringList(m_collapsedSections.values()));
        applySidebarFilter();
        break;
    }
    default:
        break;
    }
}

void RepoPage::sidebarActivated(QTreeWidgetItem *item)
{
    // Double-click on a branch checks it out.
    if (item->data(0, KindRole).toInt() == SideBranch)
        checkout(item->data(0, NameRole).toString());
}

void RepoPage::openTerminal()
{
#if defined(Q_OS_WIN)
    QProcess::startDetached(QStringLiteral("cmd.exe"),
                            {QStringLiteral("/c"), QStringLiteral("start"), QStringLiteral("cmd.exe")}, m_path);
#elif defined(Q_OS_MACOS)
    QProcess::startDetached(QStringLiteral("open"), {QStringLiteral("-a"), QStringLiteral("Terminal"), m_path});
#else
    for (const char *name : {"x-terminal-emulator", "gnome-terminal", "konsole", "xfce4-terminal", "xterm"}) {
        const QString program = QStandardPaths::findExecutable(QLatin1String(name));
        if (!program.isEmpty() && QProcess::startDetached(program, {}, m_path))
            return;
    }
    QMessageBox::information(this, tr("Terminal"), tr("No terminal program was found."));
#endif
}

} // namespace vetka
