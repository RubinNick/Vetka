#include "MainWindow.h"

#include "RepoPage.h"
#include "SettingsDialog.h"
#include "Shortcuts.h"
#include "Theme.h"
#include "WelcomePage.h"

#include "core/Accounts.h"
#include "core/RepoQueue.h"
#include "core/RepoRegistry.h"
#include "core/SshSettings.h"

#include <QActionGroup>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace vetka {

namespace {

QString askpassHelperPath()
{
#ifdef Q_OS_WIN
    const QString name = QStringLiteral("vetka-askpass.exe");
#else
    const QString name = QStringLiteral("vetka-askpass");
#endif
    const QString path = QDir(QCoreApplication::applicationDirPath()).filePath(name);
    return QFileInfo::exists(path) ? path : QString();
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent),
      m_tabs(new QTabBar(this)),
      m_pages(new QStackedWidget(this)),
      m_menu(new QMenu(this)),
      m_broker(new AskpassBroker(this)),
      m_registry(new RepoRegistry(RepoRegistry::defaultFilePath(), this)),
      m_accounts(new AccountStore(AccountStore::defaultFilePath(), this))
{
    setWindowTitle(QStringLiteral("Vetka"));
    resize(1200, 760);

    m_git = GitExecutable::locate();
    if (m_git)
        m_context.gitPath = m_git->path;
    if (m_broker->start()) {
        m_context.askpassPath = askpassHelperPath();
        m_context.askpassSocket = m_broker->socketName();
    }
    m_context.sshCommand = SshConfig::load().command();
    connect(m_broker, &AskpassBroker::promptRequested, this, &MainWindow::showPrompt);

    buildMenu();

    // The top bar: app icon, menu button, one pill per open repository, "+".
    auto *logo = new QLabel(this);
    logo->setPixmap(windowIcon().pixmap(22, 22));

    auto *menuButton = new QToolButton(this);
    menuButton->setObjectName(QStringLiteral("TopButton"));
    menuButton->setText(QStringLiteral("≡")); // the "three lines" menu sign
    menuButton->setToolTip(tr("Menu"));
    menuButton->setMenu(m_menu);
    menuButton->setPopupMode(QToolButton::InstantPopup);

    m_tabs->setObjectName(QStringLiteral("RepoTabs"));
    m_tabs->setExpanding(false);
    m_tabs->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    m_tabs->setMovable(true);
    m_tabs->setDrawBase(false);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setElideMode(Qt::ElideRight);
    connect(m_tabs, &QTabBar::currentChanged, this, [this](int index) {
        if (QWidget *page = pageAt(index))
            m_pages->setCurrentWidget(page);
    });

    auto *newTab = new QToolButton(this);
    newTab->setObjectName(QStringLiteral("TopButton"));
    newTab->setText(QStringLiteral("+"));
    newTab->setToolTip(tr("New tab"));
    connect(newTab, &QToolButton::clicked, this, &MainWindow::addWelcomeTab);

    auto *topBar = new QFrame(this);
    topBar->setObjectName(QStringLiteral("TopBar"));
    auto *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(10, 5, 10, 5);
    topLayout->setSpacing(4);
    topLayout->addWidget(logo);
    topLayout->addWidget(menuButton);
    topLayout->addWidget(m_tabs);
    topLayout->addWidget(newTab);
    topLayout->addStretch(1);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(topBar);
    layout->addWidget(m_pages, 1);
    setCentralWidget(central);

    restoreSession();
    if (m_tabs->count() == 0)
        addWelcomeTab();
}

void MainWindow::buildMenu()
{
    QAction *newTab = m_menu->addAction(tr("New &tab"), QKeySequence::AddTab, this, &MainWindow::addWelcomeTab);
    QAction *open =
        m_menu->addAction(tr("&Open repository…"), QKeySequence::Open, this, &MainWindow::chooseRepository);
    m_menu->addSeparator();

    QMenu *theme = m_menu->addMenu(tr("&Theme"));
    auto *themeGroup = new QActionGroup(this);
    const auto addTheme = [&](const QString &label, Theme::Mode mode) {
        QAction *action = theme->addAction(label, this, [mode] { Theme::setMode(mode); });
        action->setCheckable(true);
        action->setChecked(Theme::mode() == mode);
        action->setData(static_cast<int>(mode));
        themeGroup->addAction(action);
        m_themeActions.append(action);
    };
    addTheme(tr("&System"), Theme::Mode::System);
    addTheme(tr("&Light"), Theme::Mode::Light);
    addTheme(tr("&Dark"), Theme::Mode::Dark);

    QAction *settings =
        m_menu->addAction(tr("&Settings…"), QKeySequence::Preferences, this, [this] { showSettings(); });
    settings->setMenuRole(QAction::PreferencesRole); // macOS moves it into the application menu
    m_menu->addSeparator();
    using shortcuts::Command;
    QAction *keys = m_menu->addAction(tr("&Keyboard shortcuts"), shortcuts::sequence(Command::ShowShortcuts),
                                      this, &MainWindow::showShortcuts);
    m_menu->addSeparator();
    QAction *quit = m_menu->addAction(tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    // Tab keys have no menu entry; an action without a menu still reacts to its keys.
    const auto hidden = [this](Command command, auto &&run) {
        auto *action = new QAction(this);
        action->setShortcut(shortcuts::sequence(command));
        connect(action, &QAction::triggered, this, run);
        addAction(action);
    };
    hidden(Command::CloseTab, [this] { closeTab(m_tabs->currentIndex()); });
    const auto step = [this](int by) {
        const int count = m_tabs->count();
        if (count > 1)
            m_tabs->setCurrentIndex((m_tabs->currentIndex() + by + count) % count);
    };
    hidden(Command::NextTab, [step] { step(1); });
    hidden(Command::PreviousTab, [step] { step(-1); });

    // A keyboard shortcut only works while its action belongs to a visible widget, and the
    // menu is hidden most of the time. So the window owns the actions too.
    addActions({newTab, open, settings, keys, quit});

#ifdef Q_OS_MACOS
    // macOS keeps its menu bar at the top of the screen; the same commands appear there.
    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->addActions({newTab, open, settings, quit});
    QMenu *view = menuBar()->addMenu(tr("&View"));
    view->addMenu(theme);
    QMenu *help = menuBar()->addMenu(tr("&Help"));
    help->addAction(keys);
#endif
}

void MainWindow::showShortcuts()
{
    // A small two-column table, written as HTML because a message box can show that directly.
    QString rows;
    for (const shortcuts::Entry &entry : shortcuts::all()) {
        rows += QStringLiteral("<tr><td style='padding:2px 24px 2px 0'><b>%1</b></td><td>%2</td></tr>")
                    .arg(entry.keys.toHtmlEscaped(), entry.what.toHtmlEscaped());
    }
    QMessageBox box(QMessageBox::NoIcon, tr("Keyboard shortcuts"),
                    QStringLiteral("<table>%1</table>").arg(rows), QMessageBox::Close, this);
    box.setTextFormat(Qt::RichText);
    box.exec();
}

void MainWindow::showSettings(bool accountsTab)
{
    SettingsDialog dialog(m_context.gitPath, m_accounts, this);
    if (accountsTab)
        dialog.showAccounts();
    if (dialog.exec() != QDialog::Accepted)
        return;
    for (QAction *action : std::as_const(m_themeActions))
        action->setChecked(action->data().toInt() == static_cast<int>(Theme::mode()));

    // Every open tab starts git with the new SSH choice from now on.
    m_context.sshCommand = dialog.sshConfig().command();
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (auto *repo = qobject_cast<RepoPage *>(pageAt(i)))
            repo->setGitContext(m_context);
        else if (auto *welcome = qobject_cast<WelcomePage *>(pageAt(i)))
            welcome->setGitContext(m_context);
    }
}

int MainWindow::addPage(QWidget *page, const QString &title, int index)
{
    m_pages->addWidget(page);
    index = m_tabs->insertTab(index < 0 ? m_tabs->count() : index, title);
    m_tabs->setTabData(index, QVariant::fromValue(page));
    // The very first tab becomes current before its page is attached, so show it here.
    if (index == m_tabs->currentIndex())
        m_pages->setCurrentWidget(page);

    auto *close = new QToolButton(m_tabs);
    close->setObjectName(QStringLiteral("TabClose"));
    close->setText(QStringLiteral("×"));
    close->setToolTip(tr("Close tab"));
    connect(close, &QToolButton::clicked, this, [this, page] {
        for (int i = 0; i < m_tabs->count(); ++i) {
            if (pageAt(i) == page) {
                closeTab(i);
                return;
            }
        }
    });
    m_tabs->setTabButton(index, QTabBar::RightSide, close);
    return index;
}

QWidget *MainWindow::pageAt(int index) const
{
    return index < 0 ? nullptr : m_tabs->tabData(index).value<QWidget *>();
}

QWidget *MainWindow::currentPage() const
{
    return pageAt(m_tabs->currentIndex());
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    saveSession();
    QMainWindow::closeEvent(event);
}

void MainWindow::saveSession() const
{
    QStringList open;
    for (int i = 0; i < m_tabs->count(); ++i) {
        if (auto *page = qobject_cast<RepoPage *>(pageAt(i)))
            open << page->path();
    }
    auto *current = qobject_cast<RepoPage *>(currentPage());

    QSettings settings;
    settings.setValue(QStringLiteral("session/openRepositories"), open);
    settings.setValue(QStringLiteral("session/currentRepository"), current ? current->path() : QString());
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
}

void MainWindow::restoreSession()
{
    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    if (!m_git)
        return;

    const QStringList open = settings.value(QStringLiteral("session/openRepositories")).toStringList();
    const QString current = settings.value(QStringLiteral("session/currentRepository")).toString();
    for (const QString &path : open) {
        // A repository that was deleted or moved since last time is skipped quietly.
        if (QFileInfo(path).isDir())
            addRepoTab(path);
    }
    for (int i = 0; i < m_tabs->count(); ++i) {
        auto *page = qobject_cast<RepoPage *>(pageAt(i));
        if (page && page->path() == current)
            m_tabs->setCurrentIndex(i);
    }
}

QString MainWindow::gitDescription() const
{
    if (!m_git)
        return tr("Git was not found. Install Git and restart Vetka.");
    if (m_git->version < GitExecutable::minimumVersion()) {
        return tr("Git %1 is older than the supported %2. Some features may not work.")
            .arg(m_git->version.toString(), GitExecutable::minimumVersion().toString());
    }
    return tr("Using Git %1 at %2")
        .arg(m_git->version.toString(), QDir::toNativeSeparators(m_git->path));
}

void MainWindow::addWelcomeTab()
{
    auto *page = new WelcomePage(m_registry, m_accounts, m_context, gitDescription(), m_pages);
    connect(page, &WelcomePage::accountsRequested, this, [this] { showSettings(true); });
    connect(page, &WelcomePage::openRepositoryRequested, this, &MainWindow::openRepository);
    connect(page, &WelcomePage::browseRequested, this, &MainWindow::chooseRepository);
    m_tabs->setCurrentIndex(addPage(page, tr("New tab")));
}

void MainWindow::chooseRepository()
{
    const QString folder = QFileDialog::getExistingDirectory(this, tr("Open repository"));
    if (!folder.isEmpty())
        openRepository(folder);
}

void MainWindow::openRepository(const QString &folder)
{
    if (!m_git) {
        QMessageBox::warning(this, tr("Git not found"), gitDescription());
        return;
    }

    // Ask git where the repository really starts, so a subfolder opens its repository.
    auto *probe = new RepoQueue(m_context, this);
    GitCommand command;
    command.args = {QStringLiteral("rev-parse"), QStringLiteral("--show-toplevel")};
    command.workDir = folder;
    probe->run(command, this, [this, probe, folder](const GitResult &result) {
        probe->deleteLater();
        if (!result.ok()) {
            QMessageBox::warning(this, tr("Not a repository"),
                                 tr("%1 is not inside a Git repository.")
                                     .arg(QDir::toNativeSeparators(folder)));
            return;
        }
        const QString root = RepoRegistry::normalize(QString::fromUtf8(result.out).trimmed());
        m_registry->add(root); // remember it for the repository list
        addRepoTab(root);
    });
}

void MainWindow::addRepoTab(const QString &root)
{
    for (int i = 0; i < m_tabs->count(); ++i) {
        auto *open = qobject_cast<RepoPage *>(pageAt(i));
        if (open && open->path() == root) {
            m_tabs->setCurrentIndex(i);
            return;
        }
    }

    // Reuse the current tab when it is a "New tab" page.
    const int current = m_tabs->currentIndex();
    QWidget *welcome = qobject_cast<WelcomePage *>(currentPage());
    auto *page = new RepoPage(root, m_accounts, m_context, m_pages);
    connect(page, &RepoPage::settingsRequested, this, [this] { showSettings(); });
    const int index = addPage(page, QDir(root).dirName(), welcome ? current : -1);
    m_tabs->setTabToolTip(index, QDir::toNativeSeparators(root));
    m_tabs->setCurrentIndex(index);
    m_pages->setCurrentWidget(page);
    if (welcome)
        closeTab(index + 1);
}

void MainWindow::closeTab(int index)
{
    QWidget *page = pageAt(index);
    m_tabs->removeTab(index);
    if (page) {
        m_pages->removeWidget(page);
        page->deleteLater();
    }
    if (m_tabs->count() == 0)
        addWelcomeTab();
    else if (QWidget *shown = currentPage())
        m_pages->setCurrentWidget(shown);
}

void MainWindow::showPrompt(const PromptRequest &request)
{
    const QString title = request.context.isEmpty() ? QStringLiteral("Vetka")
                                                    : QDir(request.context).dirName();

    if (request.kind == PromptRequest::Kind::HostKeyConfirm) {
        const auto choice = QMessageBox::question(this, title, request.text,
                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (choice == QMessageBox::Yes)
            m_broker->answer(request.id, QStringLiteral("yes"));
        else
            m_broker->answer(request.id, QStringLiteral("no"));
        return;
    }

    bool accepted = false;
    const QString text = QInputDialog::getText(
        this, title, request.text, request.secret() ? QLineEdit::Password : QLineEdit::Normal,
        QString(), &accepted);
    if (accepted)
        m_broker->answer(request.id, text);
    else
        m_broker->reject(request.id);
}

} // namespace vetka
