#pragma once

#include "core/FileHistory.h"

#include <QWidget>

class QLabel;
class QPushButton;
class QStackedWidget;
class QToolButton;
class QTreeWidget;

namespace vetka {

class DiffView;
class RepoQueue;

// The screen for one file through time, with two pages:
// History - the commits that changed the file (also across renames) and what each one changed;
// Blame   - the file's text with, for every line, the commit that last changed it.
// It asks git itself through the repository's queue.
class FileHistoryView : public QWidget {
    Q_OBJECT
public:
    enum class Page { History, Blame };

    FileHistoryView(RepoQueue *queue, const QString &repositoryPath, QWidget *parent = nullptr);

    // Starts over with another file. "path" is relative to the repository folder.
    void open(const QString &path, Page page);

signals:
    void closeRequested();
    // "Show commit in History" was pressed.
    void showCommitRequested(const QString &commitId);

private:
    void showPage(Page page);
    void loadHistory();
    void historySelected();
    // commit empty: the file as it is on disk now.
    void loadBlame(const QString &path, const QString &commit, const QString &commitLabel);
    void blameSelected();
    void fillBlame(const Blame &blame);

    RepoQueue *m_queue;
    QString m_repositoryPath;
    QString m_path;          // the file as it is called today
    int m_request = 0;       // grows with every question to git; late answers are ignored
    bool m_historyLoaded = false;
    bool m_blameLoaded = false;

    QList<FileCommit> m_commits;
    Blame m_blame;
    QString m_blamePath;     // what the blame page shows: this file ...
    QString m_blameCommit;   // ... as of this commit (empty: now)

    QLabel *m_title;
    QLabel *m_subtitle;
    QToolButton *m_historyTab;
    QToolButton *m_blameTab;
    QStackedWidget *m_pages;

    QTreeWidget *m_commitList;
    QLabel *m_commitInfo;
    QPushButton *m_showCommit;
    QPushButton *m_blameAtCommit;
    DiffView *m_diff;

    QTreeWidget *m_blameList;
    QLabel *m_blameSubject;
    QLabel *m_blameInfo;
    QPushButton *m_blameShowCommit;
    QPushButton *m_blameBefore;
};

} // namespace vetka
