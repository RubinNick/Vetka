#pragma once

#include "core/History.h"
#include "core/RebasePlan.h"

#include <QTreeWidget>
#include <QWidget>

class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace vetka {

// The table of commits in the plan. It is a normal tree widget that reports "row A was dragged
// to position B" instead of moving the row itself; the plan screen then redraws the table.
class PlanList : public QTreeWidget {
    Q_OBJECT
public:
    using QTreeWidget::QTreeWidget;

signals:
    void rowMoved(int from, int to);

protected:
    void dropEvent(QDropEvent *event) override;
};

// The interactive rebase screen: one row per commit, oldest first. For every row the user picks
// what happens to the commit, and rows can be moved up and down.
class RebasePlanView : public QWidget {
    Q_OBJECT
public:
    explicit RebasePlanView(QWidget *parent = nullptr);

    // Shows a fresh plan. "pushed" turns on the warning that the branch is already on the server.
    void setPlan(const QList<RebaseStep> &steps, const QString &branch, bool pushed);
    QList<RebaseStep> steps() const { return m_steps; }
    // The answer to filesRequested(); ignored when the user has selected another commit meanwhile.
    void setFiles(const QString &commitId, const QList<ChangedFile> &files);

signals:
    void startRequested();
    void cancelRequested();
    void filesRequested(const QString &commitId);

private:
    void rebuild();          // fills the table from m_steps
    void selectionChanged(); // updates the message box and the file list
    void updateSummary();
    void moveRow(int from, int to);
    void setAction(int row, RebaseAction action);

    QList<RebaseStep> m_steps;
    QList<RebaseStep> m_original; // for "Reset plan"
    int m_selected = 0;
    bool m_filling = false; // true while the code itself changes widgets, to ignore their signals

    QLabel *m_intro;
    PlanList *m_list;
    QLabel *m_messageTitle;
    QPlainTextEdit *m_message;
    QLabel *m_filesTitle;
    QListWidget *m_files;
    QLabel *m_result;
    QLabel *m_warning;
    QPushButton *m_start;
};

} // namespace vetka
