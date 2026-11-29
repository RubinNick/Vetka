#pragma once

#include "core/Conflict.h"

#include <QWidget>

class QLabel;
class QPushButton;

namespace vetka {

class DiffView;

// The screen for resolving the conflicts of one file. On top the two versions side by side,
// below them the result that will be saved. For every conflict the user takes one side or both,
// or types into the result directly.
class ConflictEditor : public QWidget {
    Q_OBJECT
public:
    explicit ConflictEditor(QWidget *parent = nullptr);

    // Loads a file. "mineIsOurs" is false during a rebase, where git's "ours" side is the other
    // branch. Returns false and sets "problem" when the file cannot be edited here.
    bool open(const QString &repoPath, const QString &relativePath, bool mineIsOurs,
              const QString &currentBranch, QString *problem);

signals:
    void resolved(const QString &relativePath); // saved; the file can be marked resolved
    void cancelled();

private:
    enum Side { Mine, Theirs, Both };

    void resultChanged();           // re-reads the conflicts left in the result
    void rebuildSides();            // fills the two upper panes
    void paintResult();
    void choose(int openIndex, Side side); // openIndex counts the conflicts still in the result
    void chooseAll(Side side);
    void chooseFromPane(int paneBlock, Side side);
    void jump(int direction);
    void save();

    QString m_repoPath;
    QString m_relativePath;
    bool m_mineIsOurs = true;
    ConflictFile m_file;
    QString m_originalText;
    QList<ConflictBlock> m_original; // the conflicts as the file had them when opened
    QList<int> m_open;               // for each conflict left in the result: its number in m_original, or -1
    bool m_busy = false;

    QLabel *m_subtitle;
    QLabel *m_left;
    QLabel *m_mineTitle;
    QLabel *m_theirsTitle;
    DiffView *m_mineView;
    DiffView *m_theirsView;
    DiffView *m_result;
    QLabel *m_fileLabel;
    QPushButton *m_save;
};

} // namespace vetka
