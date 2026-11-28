#pragma once

#include <QStyledItemDelegate>

namespace vetka {

// Data stored on each row of the repository list.
namespace RepoListRole {
enum {
    Path = Qt::UserRole + 1,
    Branch,      // QString; empty until the status is known
    Changed,     // int: staged + unstaged + conflicted files
    Untracked,   // int
    Problem,     // QString; set when the folder is missing or is not a repository
    FilterText,  // QString: what the search box matches against
};
}

// Paints one repository row: name with change counters, then the branch and the folder.
class RepoListDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;
};

} // namespace vetka
