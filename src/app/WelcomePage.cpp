#include "WelcomePage.h"

#include "RepoListDelegate.h"

#include "core/RepoQueue.h"
#include "core/RepoRegistry.h"
#include "core/RepoScanner.h"
#include "core/StatusParser.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QPushButton>
#include <QShowEvent>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrentRun>

namespace vetka {

WelcomePage::WelcomePage(RepoRegistry *registry, const GitContext &context,
                         const QString &gitDescription, QWidget *parent)
    : QWidget(parent),
      m_registry(registry),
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

    auto *add = new QPushButton(tr("Add existing…"), this);
    add->setToolTip(tr("Add a repository folder from this computer"));
    auto *scan = new QPushButton(tr("Scan folder…"), this);
    scan->setToolTip(tr("Find every repository below a folder"));
    auto *refresh = new QPushButton(tr("Refresh"), this);
    connect(add, &QPushButton::clicked, this, &WelcomePage::browseRequested);
    connect(scan, &QPushButton::clicked, this, &WelcomePage::scanFolder);
    connect(refresh, &QPushButton::clicked, this, &WelcomePage::refreshStatuses);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    buttons->addWidget(add);
    buttons->addWidget(scan);
    buttons->addWidget(refresh);
    buttons->addStretch(1);

    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Search"));
    m_search->setClearButtonEnabled(true);
    m_search->setMaximumWidth(720);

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
    m_list->setMaximumWidth(960);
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

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(48, 36, 48, 16);
    layout->setSpacing(12);
    layout->addWidget(title);
    layout->addLayout(buttons);
    layout->addWidget(m_search);
    layout->addWidget(m_empty, 1);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_message);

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
