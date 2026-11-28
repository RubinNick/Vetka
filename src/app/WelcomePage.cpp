#include "WelcomePage.h"

#include "CloneDialog.h"
#include "HostingClient.h"
#include "Icons.h"
#include "RepoListDelegate.h"

#include "core/RepoQueue.h"
#include "core/RepoRegistry.h"
#include "core/RepoScanner.h"
#include "core/StatusParser.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QShowEvent>
#include <QSortFilterProxyModel>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace vetka {

WelcomePage::WelcomePage(RepoRegistry *registry, AccountStore *accounts, const GitContext &context,
                         const QString &gitDescription, QWidget *parent)
    : QWidget(parent),
      m_context(context),
      m_registry(registry),
      m_accounts(accounts),
      m_hosting(new HostingClient(this)),
      m_queue(new RepoQueue(context, this)),
      m_model(new QStandardItemModel(this)),
      m_proxy(new QSortFilterProxyModel(this)),
      m_hasGit(!context.gitPath.isEmpty())
{
    auto *title = new QLabel(tr("Local repositories"), this);
    QFont titleFont = title->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 2.2);
    titleFont.setWeight(QFont::Light);
    title->setFont(titleFont);

    // --- The slim toolbar -------------------------------------------------------------------
    const auto segment = [this](const QString &text, const char *name) {
        auto *button = new QToolButton(this);
        button->setObjectName(QLatin1String(name));
        button->setText(text);
        button->setCheckable(true);
        return button;
    };
    QToolButton *local = segment(tr("Local"), "SegLeft");
    QToolButton *remote = segment(tr("Remote"), "SegRight");
    local->setChecked(true);
    auto *source = new QButtonGroup(this); // only one of the two can be pressed
    source->addButton(local, 0);
    source->addButton(remote, 1);

    const auto tool = [this](const QString &text, Glyph glyph, const QString &tip) {
        auto *button = new QPushButton(lineIcon(glyph), text, this);
        button->setObjectName(QStringLiteral("Tool"));
        button->setToolTip(tip);
        return button;
    };
    QPushButton *clone = tool(tr("Clone"), Glyph::Clone, tr("Download a repository from a URL"));
    QPushButton *add = tool(tr("Add"), Glyph::Add, tr("Add a repository folder from this computer"));
    QPushButton *create = tool(tr("Create"), Glyph::Create, tr("Start a new repository in a folder"));
    clone->setEnabled(m_hasGit);
    create->setEnabled(m_hasGit);
    connect(clone, &QPushButton::clicked, this, &WelcomePage::cloneRepository);
    connect(add, &QPushButton::clicked, this, &WelcomePage::browseRequested);
    connect(create, &QPushButton::clicked, this, &WelcomePage::createRepository);

    const auto flat = [this](const QString &text, Glyph glyph, const QString &tip) {
        auto *button = new QToolButton(this);
        button->setObjectName(QStringLiteral("Flat"));
        button->setText(text);
        button->setIcon(lineIcon(glyph));
        button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        button->setToolTip(tip);
        return button;
    };
    QToolButton *refresh = flat(tr("Refresh"), Glyph::Refresh, tr("Read branches and changes again"));
    QToolButton *scan = flat(tr("Scan folder"), Glyph::Scan, tr("Find every repository below a folder"));
    connect(refresh, &QToolButton::clicked, this, &WelcomePage::refreshStatuses);
    connect(scan, &QToolButton::clicked, this, &WelcomePage::scanFolder);

    auto *divider = new QFrame(this);
    divider->setObjectName(QStringLiteral("Divider"));
    divider->setFixedSize(1, 22);

    auto *strip = new QFrame(this);
    strip->setObjectName(QStringLiteral("ToolStrip"));
    auto *stripLayout = new QHBoxLayout(strip);
    stripLayout->setContentsMargins(12, 7, 12, 7);
    stripLayout->setSpacing(8);
    auto *segments = new QHBoxLayout;
    segments->setSpacing(0);
    segments->addWidget(local);
    segments->addWidget(remote);
    stripLayout->addLayout(segments);
    stripLayout->addSpacing(6);
    stripLayout->addWidget(divider);
    stripLayout->addSpacing(6);
    stripLayout->addWidget(clone);
    stripLayout->addWidget(add);
    stripLayout->addWidget(create);
    stripLayout->addStretch(1);
    stripLayout->addWidget(refresh);
    stripLayout->addWidget(scan);

    m_search = new QLineEdit(this);
    m_search->setObjectName(QStringLiteral("Search"));
    m_search->setPlaceholderText(tr("Search"));
    m_search->setClearButtonEnabled(true);
    m_search->setMaximumWidth(780);

    m_proxy->setSourceModel(m_model);
    m_proxy->setFilterRole(RepoListRole::FilterText);
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->setSortCaseSensitivity(Qt::CaseInsensitive);
    m_proxy->sort(0);
    connect(m_search, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_proxy->setFilterFixedString(text);
        updateEmptyState();
    });

    m_list = new QListView(this);
    m_list->setModel(m_proxy);
    m_list->setItemDelegate(new RepoListDelegate(m_list));
    m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setUniformItemSizes(true);
    m_list->setMouseTracking(true); // rows highlight under the pointer
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->viewport()->setAutoFillBackground(false);
    m_list->setMaximumWidth(780);
    // "activated" covers double-click and the Enter key.
    connect(m_list, &QListView::activated, this, &WelcomePage::openIndex);
    connect(m_list, &QListView::customContextMenuRequested, this, &WelcomePage::showContextMenu);
    // Enter in the search box opens the first match.
    connect(m_search, &QLineEdit::returnPressed, this, [this] {
        if (m_proxy->rowCount() > 0)
            openIndex(m_proxy->index(0, 0));
    });

    m_empty = new QLabel(this);
    m_empty->setEnabled(false);
    m_empty->setWordWrap(true);
    m_empty->setAlignment(Qt::AlignLeft | Qt::AlignTop);

    m_message = new QLabel(gitDescription, this);
    m_message->setEnabled(false);
    auto *status = new QFrame(this);
    status->setObjectName(QStringLiteral("StatusStrip"));
    auto *statusLayout = new QHBoxLayout(status);
    statusLayout->setContentsMargins(12, 6, 12, 6);
    statusLayout->addWidget(m_message);

    // --- The two bodies: repositories on this computer, and on hosting services -------------
    auto *localBody = new QWidget(this);
    auto *localLayout = new QVBoxLayout(localBody);
    localLayout->setContentsMargins(56, 36, 56, 0);
    localLayout->setSpacing(14);
    localLayout->addWidget(title);
    localLayout->addWidget(m_search);
    localLayout->addWidget(m_empty, 1);
    localLayout->addWidget(m_list, 1);

    auto *remoteTitle = new QLabel(tr("Remote repositories"), this);
    remoteTitle->setFont(titleFont);
    m_accountPicker = new QComboBox(this);
    m_accountPicker->setMinimumWidth(260);
    auto *reload = new QPushButton(tr("Reload"), this);
    reload->setObjectName(QStringLiteral("Tool"));
    auto *manage = new QPushButton(tr("Accounts…"), this);
    manage->setObjectName(QStringLiteral("Tool"));
    connect(reload, &QPushButton::clicked, this, &WelcomePage::loadRemoteRepositories);
    connect(manage, &QPushButton::clicked, this, &WelcomePage::accountsRequested);
    connect(m_accountPicker, &QComboBox::activated, this, &WelcomePage::loadRemoteRepositories);
    auto *accountRow = new QHBoxLayout;
    accountRow->setSpacing(8);
    accountRow->addWidget(m_accountPicker);
    accountRow->addWidget(reload);
    accountRow->addWidget(manage);
    accountRow->addStretch(1);

    m_remoteSearch = new QLineEdit(this);
    m_remoteSearch->setObjectName(QStringLiteral("Search"));
    m_remoteSearch->setPlaceholderText(tr("Search"));
    m_remoteSearch->setClearButtonEnabled(true);
    m_remoteSearch->setMaximumWidth(780);
    m_remoteList = new QListWidget(this);
    m_remoteList->setFrameShape(QFrame::NoFrame);
    m_remoteList->setMaximumWidth(780);
    m_remoteList->setSpacing(2);
    m_remoteList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_remoteList->viewport()->setAutoFillBackground(false);
    m_remoteMessage = new QLabel(this);
    m_remoteMessage->setEnabled(false);
    m_remoteMessage->setWordWrap(true);
    m_remoteMessage->setMaximumWidth(780);
    connect(m_remoteSearch, &QLineEdit::textChanged, this, [this](const QString &text) {
        for (int i = 0; i < m_remoteList->count(); ++i) {
            QListWidgetItem *item = m_remoteList->item(i);
            item->setHidden(!item->text().contains(text, Qt::CaseInsensitive));
        }
    });
    // Double-click or Enter on a repository starts cloning it.
    connect(m_remoteList, &QListWidget::itemActivated, this, &WelcomePage::cloneRemote);

    auto *remoteBody = new QWidget(this);
    auto *remoteLayout = new QVBoxLayout(remoteBody);
    remoteLayout->setContentsMargins(56, 36, 56, 0);
    remoteLayout->setSpacing(14);
    remoteLayout->addWidget(remoteTitle);
    remoteLayout->addLayout(accountRow);
    remoteLayout->addWidget(m_remoteSearch);
    remoteLayout->addWidget(m_remoteMessage);
    remoteLayout->addWidget(m_remoteList, 1);

    connect(m_accounts, &AccountStore::changed, this, &WelcomePage::fillAccountPicker);
    fillAccountPicker();

    auto *bodies = new QStackedWidget(this);
    bodies->addWidget(localBody);
    bodies->addWidget(remoteBody);
    connect(source, &QButtonGroup::idClicked, this, [this, bodies](int index) {
        bodies->setCurrentIndex(index);
        if (index == 1 && m_remoteList->count() == 0)
            loadRemoteRepositories();
    });

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(strip);
    layout->addWidget(bodies, 1);
    layout->addWidget(status);

    connect(m_registry, &RepoRegistry::changed, this, &WelcomePage::rebuild);
    rebuild();
}

void WelcomePage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // Coming back to this tab: the counts may be out of date.
    if (!event->spontaneous())
        refreshStatuses();
}

void WelcomePage::rebuild()
{
    m_model->clear();
    m_items.clear();

    const QStringList paths = m_registry->paths();
    for (const QString &path : paths) {
        const QString name = QDir(path).dirName();
        auto *item = new QStandardItem(name);
        item->setData(path, RepoListRole::Path);
        item->setData(name + QLatin1Char(' ') + path, RepoListRole::FilterText);
        item->setToolTip(QDir::toNativeSeparators(path));
        m_model->appendRow(item);
        m_items.insert(path, item);
    }
    updateEmptyState();
    if (isVisible())
        refreshStatuses();
}

void WelcomePage::updateEmptyState()
{
    if (m_model->rowCount() == 0) {
        m_empty->setText(tr("No repositories yet. Add a folder that contains a Git repository, "
                            "or scan a folder such as your projects folder to find them all."));
    } else if (m_proxy->rowCount() == 0) {
        m_empty->setText(tr("No repository matches \"%1\".").arg(m_search->text()));
    }
    m_empty->setVisible(m_proxy->rowCount() == 0);
    m_list->setVisible(m_proxy->rowCount() > 0);
}

void WelcomePage::refreshStatuses()
{
    for (auto it = m_items.constBegin(); it != m_items.constEnd(); ++it)
        requestStatus(it.key());
}

void WelcomePage::requestStatus(const QString &path)
{
    QStandardItem *item = m_items.value(path);
    if (!item)
        return;
    if (!QFileInfo(path).isDir()) {
        item->setData(tr("Folder not found"), RepoListRole::Problem);
        return;
    }
    if (!m_hasGit)
        return;

    GitCommand command;
    command.args = statusArguments();
    command.workDir = path;
    m_queue->run(command, this, [this, path](const GitResult &result) { applyStatus(path, result); });
}

void WelcomePage::applyStatus(const QString &path, const GitResult &result)
{
    // The list may have been rebuilt while git was running.
    QStandardItem *item = m_items.value(path);
    if (!item)
        return;
    if (!result.ok()) {
        if (!result.cancelled)
            item->setData(tr("Not a repository"), RepoListRole::Problem);
        return;
    }

    const StatusSummary status = parseStatus(result.out);
    item->setData(QString(), RepoListRole::Problem);
    item->setData(status.detached() ? tr("detached %1").arg(status.headCommit.left(8)) : status.branch,
                  RepoListRole::Branch);
    item->setData(status.staged + status.unstaged + status.conflicted, RepoListRole::Changed);
    item->setData(status.untracked, RepoListRole::Untracked);
}

void WelcomePage::scanFolder()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Scan folder for repositories"));
    if (folder.isEmpty())
        return;

    m_message->setText(tr("Scanning %1…").arg(QDir::toNativeSeparators(folder)));
    // The scan reads the disk, so it runs on a background thread and reports back here.
    auto *watcher = new QFutureWatcher<QStringList>(this);
    connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher] {
        const QStringList found = watcher->result();
        const int added = m_registry->addAll(found);
        m_message->setText(tr("Repositories found: %1, new in the list: %2").arg(found.size()).arg(added));
        watcher->deleteLater();
    });
    watcher->setFuture(QtConcurrent::run([folder] { return RepoScanner::scan(folder); }));
}

void WelcomePage::setGitContext(const GitContext &context)
{
    m_context = context;
    m_queue->setContext(context);
}

void WelcomePage::cloneRepository()
{
    CloneDialog dialog(m_context, this);
    if (dialog.exec() == QDialog::Accepted)
        emit openRepositoryRequested(dialog.clonedPath());
}

void WelcomePage::fillAccountPicker()
{
    const QString before = m_accountPicker->currentData().toString();
    m_accountPicker->clear();
    const QList<Account> accounts = m_accounts->accounts();
    for (const Account &account : accounts) {
        if (hosting::supportsApi(account.kind))
            m_accountPicker->addItem(account.label(), account.id());
    }
    const int again = m_accountPicker->findData(before);
    if (again >= 0)
        m_accountPicker->setCurrentIndex(again);
    m_accountPicker->setEnabled(m_accountPicker->count() > 0);
    m_remoteList->clear();
    if (m_accountPicker->count() == 0) {
        m_remoteMessage->setText(tr("Add a GitHub, GitLab or Bitbucket account to see its repositories here. "
                                    "Press \"Accounts…\" to add one."));
        m_remoteMessage->setVisible(true);
    } else if (isVisible()) {
        loadRemoteRepositories();
    }
}

void WelcomePage::loadRemoteRepositories()
{
    const QString id = m_accountPicker->currentData().toString();
    Account chosen;
    bool found = false;
    const QList<Account> accounts = m_accounts->accounts();
    for (const Account &account : accounts) {
        if (account.id() == id) {
            chosen = account;
            found = true;
        }
    }
    if (!found)
        return;

    m_remoteList->clear();
    m_remoteMessage->setVisible(true);
    const QString token = GitCredentials(m_context.gitPath).token(chosen);
    if (token.isEmpty()) {
        m_remoteMessage->setText(tr("No saved token was found for %1. Remove the account and add it again.")
                                     .arg(chosen.label()));
        return;
    }
    m_remoteMessage->setText(tr("Loading repositories of %1…").arg(chosen.label()));
    m_hosting->listRepositories(chosen, token, [this, id](bool ok, const QList<RemoteRepo> &repos, const QString &error) {
        if (m_accountPicker->currentData().toString() != id)
            return; // another account was chosen while this answer was on its way
        m_remoteList->clear();
        if (!ok) {
            m_remoteMessage->setText(error);
            return;
        }
        for (const RemoteRepo &repo : repos) {
            QString text = repo.fullName;
            if (repo.isPrivate)
                text += tr("   (private)");
            if (!repo.description.isEmpty())
                text += QLatin1Char('\n') + repo.description;
            auto *item = new QListWidgetItem(text, m_remoteList);
            item->setData(Qt::UserRole, repo.cloneUrl);
            item->setData(Qt::UserRole + 1, id);
            item->setToolTip(tr("Double-click to clone %1").arg(repo.cloneUrl));
        }
        m_remoteMessage->setVisible(repos.isEmpty());
        m_remoteMessage->setText(tr("This account has no repositories yet."));
        const QString filter = m_remoteSearch->text();
        if (!filter.isEmpty())
            emit m_remoteSearch->textChanged(filter);
    });
}

void WelcomePage::cloneRemote(QListWidgetItem *item)
{
    const QString url = item->data(Qt::UserRole).toString();
    const QString accountId = item->data(Qt::UserRole + 1).toString();
    CloneDialog dialog(m_context, this);
    dialog.setUrl(url);
    // Clone as this account, and remember the choice inside the new repository.
    const QList<Account> accounts = m_accounts->accounts();
    for (const Account &account : accounts) {
        if (account.id() == accountId)
            dialog.setAccount(account);
    }
    if (dialog.exec() == QDialog::Accepted)
        emit openRepositoryRequested(dialog.clonedPath());
}

void WelcomePage::createRepository()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Folder for the new repository"));
    if (folder.isEmpty())
        return;
    if (RepoScanner::isRepository(folder)) {
        emit openRepositoryRequested(folder); // already a repository: just open it
        return;
    }

    GitCommand command;
    command.args = {QStringLiteral("init")};
    command.workDir = folder;
    command.write = true;
    m_queue->run(command, this, [this, folder](const GitResult &result) {
        if (result.ok()) {
            emit openRepositoryRequested(folder);
            return;
        }
        QMessageBox::warning(this, tr("Create repository"),
                             tr("Could not create a repository in %1.\n\n%2")
                                 .arg(QDir::toNativeSeparators(folder), QString::fromUtf8(result.err).trimmed()));
    });
}

void WelcomePage::openIndex(const QModelIndex &index)
{
    const QString path = index.data(RepoListRole::Path).toString();
    if (!path.isEmpty())
        emit openRepositoryRequested(path);
}

void WelcomePage::showContextMenu(const QPoint &position)
{
    const QModelIndex index = m_list->indexAt(position);
    if (!index.isValid())
        return;
    const QString path = index.data(RepoListRole::Path).toString();

    QMenu menu(this);
    menu.addAction(tr("Open"), this, [this, index] { openIndex(index); });
    menu.addAction(tr("Show in file manager"), this,
                   [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); });
    menu.addSeparator();
    // Only forgets the entry. Nothing on disk is touched.
    menu.addAction(tr("Remove from list"), this, [this, path] { m_registry->remove(path); });
    menu.exec(m_list->viewport()->mapToGlobal(position));
}

} // namespace vetka
