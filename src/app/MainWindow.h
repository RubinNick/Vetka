#pragma once

#include "core/AskpassBroker.h"
#include "core/GitContext.h"
#include "core/GitExecutable.h"

#include <QMainWindow>

#include <optional>

class QMenu;
class QStackedWidget;
class QTabBar;

namespace vetka {

class AccountStore;
class RepoRegistry;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    // Opens the folder in a new tab, or switches to its tab when it is already open.
    void openRepository(const QString &folder);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildMenu();
    void showShortcuts();
    void showSettings(bool accountsTab = false);
    void addWelcomeTab();
    // Tabs and pages are kept together by storing the page inside its tab.
    int addPage(QWidget *page, const QString &title, int index = -1);
    QWidget *pageAt(int index) const;
    QWidget *currentPage() const;
    void addRepoTab(const QString &root);
    void restoreSession();
    void saveSession() const;
    void chooseRepository();
    void closeTab(int index);
    void showPrompt(const PromptRequest &request);
    QString gitDescription() const;

    QTabBar *m_tabs;
    QStackedWidget *m_pages;
    QMenu *m_menu;
    QList<QAction *> m_themeActions;
    AskpassBroker *m_broker;
    RepoRegistry *m_registry;
    AccountStore *m_accounts;
    std::optional<GitInfo> m_git;
    GitContext m_context;
};

} // namespace vetka
