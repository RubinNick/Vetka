#pragma once

#include "core/GitContext.h"
#include "core/GitTypes.h"

#include <QWidget>

class QLabel;
class QPushButton;

namespace vetka {

class RepoQueue;

// One repository tab. In M0 it shows the branch and the number of pending changes, which proves
// the whole path from the window through the queue to git and back.
class RepoPage : public QWidget {
    Q_OBJECT
public:
    RepoPage(const QString &path, const GitContext &context, QWidget *parent = nullptr);

    QString path() const { return m_path; }
    void refresh();

signals:
    void titleChanged(const QString &title);

private:
    void onStatus(const GitResult &result);

    QString m_path;
    RepoQueue *m_queue;
    QLabel *m_branch;
    QLabel *m_changes;
    QPushButton *m_refresh;
};

} // namespace vetka
