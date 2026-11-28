#pragma once

#include "core/History.h"

#include <QAbstractTableModel>
#include <QStyledItemDelegate>

namespace vetka {

// The rows of the history table. When files wait to be committed, the first row is
// "Uncommitted changes" and the commits follow.
class HistoryModel : public QAbstractTableModel {
    Q_OBJECT
public:
    enum Column { Graph, Description, Date, Author, Hash, ColumnCount };

    using QAbstractTableModel::QAbstractTableModel;

    void setHistory(const QList<Commit> &commits, int pendingFiles);

    bool hasWorkingRow() const { return m_pending > 0; }
    bool isWorkingRow(int row) const { return hasWorkingRow() && row == 0; }
    // The commit shown in a row; nullptr for the "Uncommitted changes" row.
    const Commit *commitAt(int row) const;
    const GraphRow *graphAt(int row) const;
    int rowOfCommit(const QString &id) const;
    int graphWidth() const { return m_graphWidth; } // widest row, in lanes
    // True when the checked-out commit is the newest one, so the "Uncommitted changes" dot can
    // be joined to it with a line.
    bool headIsFirst() const { return m_headIsFirst; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override;

private:
    QList<Commit> m_commits;
    QList<GraphRow> m_graph;
    int m_pending = 0;
    int m_graphWidth = 1;
    bool m_headIsFirst = false;
};

// Draws the branch lines in the Graph column and the branch and tag labels in front of the
// commit message.
class HistoryDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    static constexpr int RowHeight = 26;
    static constexpr int LaneWidth = 16;
    static constexpr int GraphMargin = 14;

    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override;

private:
    void paintGraph(QPainter *painter, const QRect &rect, const HistoryModel *model, int row) const;
    void paintDescription(QPainter *painter, const QStyleOptionViewItem &option,
                          const HistoryModel *model, int row) const;
};

} // namespace vetka
