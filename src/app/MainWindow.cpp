#include "MainWindow.h"

#include "RepoPage.h"
#include "Theme.h"
#include "WelcomePage.h"

#include "core/RepoQueue.h"
#include "core/RepoRegistry.h"

#include <QActionGroup>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QMenuBar>
#include <QMessageBox>
#include <QSettings>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>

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
      m_tabs(new QTabWidget(this)),
      m_broker(new AskpassBroker(this)),
      m_registry(new RepoRegistry(RepoRegistry::defaultFilePath(), this))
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
    connect(m_broker, &AskpassBroker::promptRequested, this, &MainWindow::showPrompt);

    m_tabs->setDocumentMode(true);
    m_tabs->setTabsClosable(true);
    m_tabs->setMovable(true);
    connect(m_tabs, &QTabWidget::tabCloseRequested, this, &MainWindow::closeTab);

    auto *newTab = new QToolButton(m_tabs);
    newTab->setText(QStringLiteral("+"));
    newTab->setToolTip(tr("New tab"));
    newTab->setAutoRaise(true);
    connect(newTab, &QToolButton::clicked, this, &MainWindow::addWelcomeTab);
    m_tabs->setCornerWidget(newTab, Qt::TopRightCorner);
    setCentralWidget(m_tabs);

    QMenu *file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("New &tab"), QKeySequence::AddTab, this, &MainWindow::addWelcomeTab);
    file->addAction(tr("&Open repository…"), QKeySequence::Open, this, &MainWindow::chooseRepository);
    file->addSeparator();
    file->addAction(tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);

    QMenu *view = menuBar()->addMenu(tr("&View"));
    QMenu *theme = view->addMenu(tr("&Theme"));
    auto *themeGroup = new QActionGroup(this);
    const auto addTheme = [&](const QString &label, Theme::Mode mode) {
        QAction *action = theme->addAction(label, this, [mode] { Theme::setMode(mode); });
        action->setCheckable(true);
        action->setChecked(Theme::mode() == mode);
        themeGroup->addAction(action);
    };
    addTheme(tr("&System"), Theme::Mode::System);
    addTheme(tr("&Light"), Theme::Mode::Light);
    addTheme(tr("&Dark"), Theme::Mode::Dark);

    restoreSession();
    if (m_tabs->count() == 0)
        addWelcomeTab();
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
        if (auto *page = qobject_cast<RepoPage *>(m_tabs->widget(i)))
            open << page->path();
    }
    auto *current = qobject_cast<RepoPage *>(m_tabs->currentWidget());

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
        auto *page = qobject_cast<RepoPage *>(m_tabs->widget(i));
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
    auto *page = new WelcomePage(m_registry, m_context, gitDescription(), m_tabs);
    connect(page, &WelcomePage::openRepositoryRequested, this, &MainWindow::openRepository);
    connect(page, &WelcomePage::browseRequested, this, &MainWindow::chooseRepository);
    m_tabs->setCurrentIndex(m_tabs->addTab(page, tr("New tab")));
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
        auto *open = qobject_cast<RepoPage *>(m_tabs->widget(i));
        if (open && open->path() == root) {
            m_tabs->setCurrentIndex(i);
            return;
        }
    }

    // Reuse the current tab when it is a "New tab" page.
    const int current = m_tabs->currentIndex();
    const bool replace = qobject_cast<WelcomePage *>(m_tabs->currentWidget()) != nullptr;
    auto *page = new RepoPage(root, m_context, m_tabs);
    const int index = m_tabs->insertTab(replace ? current : m_tabs->count(), page, QDir(root).dirName());
    m_tabs->setTabToolTip(index, QDir::toNativeSeparators(root));
    m_tabs->setCurrentIndex(index);
    if (replace) {
        QWidget *welcome = m_tabs->widget(index + 1);
        m_tabs->removeTab(index + 1);
        welcome->deleteLater();
    }
}

void MainWindow::closeTab(int index)
{
    QWidget *page = m_tabs->widget(index);
    m_tabs->removeTab(index);
    if (page)
        page->deleteLater();
    if (m_tabs->count() == 0)
        addWelcomeTab();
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
