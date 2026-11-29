#pragma once

#include "core/PullRequests.h"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;

namespace vetka {

class RepoQueue;

// Asks for everything a new pull request needs: which branch into which, a title and a text.
// It looks at the commits between the two branches to suggest the title and the text, and
// tells whether the branch still has to be pushed.
class NewPullRequestDialog : public QDialog {
    Q_OBJECT
public:
    struct State
    {
        QString where;              // "github.com/RubinNick/Vetka · signed in as RubinNick"
        QString repositoryPath;
        QStringList localBranches;
        QStringList remoteBranches; // of origin, without "origin/"
        QString currentBranch;
        QString preferredTarget;    // may be empty
    };

    NewPullRequestDialog(const State &state, RepoQueue *queue, QWidget *parent = nullptr);

    NewPullRequest request() const;
    // The source branch has commits the host does not have yet.
    bool needsPush() const { return m_needsPush; }
    bool openInBrowser() const;

private:
    void branchesChanged();
    void updateState();

    State m_state;
    RepoQueue *m_queue;
    bool m_needsPush = false;
    bool m_hasCommits = false;
    bool m_looking = false;
    bool m_titleTyped = false; // the user wrote a title; do not replace it with a suggestion
    bool m_textTyped = false;
    int m_generation = 0;

    QComboBox *m_from;
    QComboBox *m_into;
    QLabel *m_notice;
    QLineEdit *m_title;
    QPlainTextEdit *m_text;
    QCheckBox *m_draft;
    QCheckBox *m_browser;
    QPushButton *m_create;
};

} // namespace vetka
