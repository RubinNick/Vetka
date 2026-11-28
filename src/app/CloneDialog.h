#pragma once

#include "core/Accounts.h"
#include "core/GitContext.h"

#include <QDialog>
#include <QPointer>

class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;

namespace vetka {

class GitOperation;
class RepoQueue;

// Asks where to clone from and to, runs "git clone" and shows its progress.
class CloneDialog : public QDialog {
    Q_OBJECT
public:
    CloneDialog(const GitContext &context, QWidget *parent = nullptr);

    // The folder of the new working copy; valid after the dialog was accepted.
    QString clonedPath() const { return m_clonedPath; }

    // "https://host/team/project.git" and "git@host:team/project.git" both give "project".
    static QString nameFromUrl(const QString &url);

    void setUrl(const QString &url);
    // Clone as this account and store the choice in the new repository's own settings.
    void setAccount(const Account &account);

    void reject() override;

private:
    void startClone();
    void updateState();
    void browse();

    RepoQueue *m_queue;
    QLineEdit *m_url;
    QLineEdit *m_parentFolder;
    QLineEdit *m_name;
    QLabel *m_status;
    QProgressBar *m_progress;
    QPushButton *m_clone;
    QPointer<GitOperation> m_operation;
    QString m_clonedPath;
    bool m_nameEdited = false;
    Account m_account; // empty user name: no particular account
};

} // namespace vetka
