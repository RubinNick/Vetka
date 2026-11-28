#pragma once

#include "core/AskpassBroker.h"
#include "core/GitContext.h"
#include "core/GitExecutable.h"

#include <QMainWindow>

#include <optional>

class QTabWidget;

namespace vetka {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

    // Opens the folder in a new tab, or switches to its tab when it is already open.
    void openRepository(const QString &folder);

private:
    void addWelcomeTab();
    void chooseRepository();
    void closeTab(int index);
    void showPrompt(const PromptRequest &request);
    QString gitDescription() const;

    QTabWidget *m_tabs;
    AskpassBroker *m_broker;
    std::optional<GitInfo> m_git;
    GitContext m_context;
};

} // namespace vetka
