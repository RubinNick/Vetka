#pragma once

#include "core/GitFlow.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;

namespace vetka {

// The git-flow window: set the repository up, start a feature, release or hotfix, or finish
// one. The window only collects the choice; the repository page then runs the git commands.
class GitFlowDialog : public QDialog {
    Q_OBJECT
public:
    // What the user asked for when the window closed with accept().
    struct Request
    {
        enum Type { None, Setup, Start, Finish };
        Type type = None;
        FlowSettings settings;                 // Setup: the new settings
        FlowKind kind = FlowKind::None;        // Start
        QString name;                          // Start: the name without the prefix
        QString branch;                        // Finish: the full branch name
        FinishOptions options;                 // Finish
    };

    struct State
    {
        FlowSettings settings;
        QStringList localBranches;
        QString currentBranch;
        bool uncommittedChanges = false; // finishing needs a clean folder
        bool hasOrigin = false;          // pushing needs the remote "origin"
    };

    explicit GitFlowDialog(const State &state, QWidget *parent = nullptr);

    Request request() const { return m_request; }

private:
    QWidget *buildSetupPage();
    QWidget *buildMainPage();
    void updateFinish();
    void saveSetup();
    void start(FlowKind kind, QLineEdit *name);
    void finish();

    State m_state;
    Request m_request;
    QStackedWidget *m_pages;

    // Setup page
    QComboBox *m_main = nullptr;
    QComboBox *m_develop = nullptr;
    QLineEdit *m_featurePrefix = nullptr;
    QLineEdit *m_releasePrefix = nullptr;
    QLineEdit *m_hotfixPrefix = nullptr;
    QLineEdit *m_tagPrefix = nullptr;
    QLabel *m_setupProblem = nullptr;

    // Main page
    QComboBox *m_finishBranch = nullptr;
    QLabel *m_finishText = nullptr;
    QCheckBox *m_deleteBranch = nullptr;
    QCheckBox *m_rebaseFirst = nullptr;
    QCheckBox *m_push = nullptr;
    QPushButton *m_finishButton = nullptr;
    QLabel *m_startProblem = nullptr;
};

} // namespace vetka
