#include "HistoryView.h"

#include "Theme.h"

#include <QApplication>
#include <QDateTime>
#include <QPainter>
#include <QTreeView>
#include <QPainterPath>

namespace vetka {

void HistoryModel::setHistory(const QList<Commit> &commits, int pendingFiles)
{
    beginResetModel();
    m_commits = commits;
    m_graph = layoutGraph(commits);
    m_pending = pendingFiles;
    m_graphWidth = 1;
    for (const GraphRow &row : std::as_const(m_graph))
        m_graphWidth = qMax(m_graphWidth, row.width);
    m_headIsFirst = false;
    if (!m_commits.isEmpty()) {
        for (const RefLabel &ref : m_commits.first().refs)
            m_headIsFirst = m_headIsFirst || ref.current;
    }
    endResetModel();
}

const Commit *HistoryModel::commitAt(int row) const
{
    const int index = row - (hasWorkingRow() ? 1 : 0);
    return index >= 0 && index < m_commits.size() ? &m_commits.at(index) : nullptr;
}

const GraphRow *HistoryModel::graphAt(int row) const
{
    const int index = row - (hasWorkingRow() ? 1 : 0);
    return index >= 0 && index < m_graph.size() ? &m_graph.at(index) : nullptr;
}

int HistoryModel::rowOfCommit(const QString &id) const
{
    for (int i = 0; i < m_commits.size(); ++i) {
        if (m_commits.at(i).id == id)
            return i + (hasWorkingRow() ? 1 : 0);
    }
    return -1;
}

int HistoryModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_commits.size()) + (hasWorkingRow() ? 1 : 0);
}

int HistoryModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : ColumnCount;
}

QVariant HistoryModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid())
        return {};
    const Commit *commit = commitAt(index.row());

    if (role == Qt::DisplayRole) {
        if (!commit) {
            switch (index.column()) {
            case Description: return tr("Uncommitted changes");
            case Date: return tr("Now");
            case Author:
            case Hash: return QStringLiteral("*");
            default: return {};
            }
        }
        switch (index.column()) {
        case Description: return commit->subject;
        case Date:
            return QDateTime::fromSecsSinceEpoch(commit->time).toString(QStringLiteral("d MMM yyyy HH:mm"));
        case Author: return commit->author;
        case Hash: return commit->id.left(7);
        default: return {};
        }
    }
    if (role == Qt::ToolTipRole && commit && index.column() == Hash)
        return commit->id;
    return {};
}

QVariant HistoryModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
        return {};
    switch (section) {
    case Graph: return tr("Graph");
    case Description: return tr("Description");
    case Date: return tr("Date");
    case Author: return tr("Author");
    case Hash: return tr("Commit");
    default: return {};
    }
}

namespace {

QColor laneColor(int index)
{
    static const QColor dark[] = {QColor(0x5a, 0xa2, 0xff), QColor(0xf0, 0x71, 0x9f), QColor(0xf2, 0xb1, 0x4b),
                                  QColor(0x58, 0xc9, 0xa0), QColor(0xb3, 0x92, 0xf0), QColor(0x4f, 0xc6, 0xd9)};
    static const QColor light[] = {QColor(0x2f, 0x7f, 0xd6), QColor(0xd6, 0x45, 0x7a), QColor(0xc9, 0x82, 0x0a),
                                   QColor(0x1f, 0x94, 0x6b), QColor(0x7d, 0x58, 0xd0), QColor(0x12, 0x8f, 0xa6)};
    return (Theme::isDark() ? dark : light)[index % 6];
}

} // namespace

QSize HistoryDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(RowHeight);
    return size;
}

void HistoryDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                            const QModelIndex &index) const
{
    const auto *model = qobject_cast<const HistoryModel *>(index.model());
    if (!model || (index.column() != HistoryModel::Graph && index.column() != HistoryModel::Description)) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    // The standard background first, so selection looks the same in every column.
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    opt.text.clear();
    const QWidget *widget = opt.widget;
    (widget ? widget->style() : QApplication::style())
        ->drawPrimitive(QStyle::PE_PanelItemViewItem, &opt, painter, widget);

    if (index.column() == HistoryModel::Graph)
        paintGraph(painter, opt.rect, model, index.row());
    else
        paintDescription(painter, opt, model, index.row());
}

void HistoryDelegate::paintGraph(QPainter *painter, const QRect &rect, const HistoryModel *model,
                                 int row) const
{
    painter->save();
    painter->setClipRect(rect);
    painter->setRenderHint(QPainter::Antialiasing);

    const auto laneX = [&rect](int lane) { return rect.left() + GraphMargin + lane * LaneWidth + 0.5; };
    const qreal top = rect.top();
    const qreal middle = rect.top() + rect.height() / 2.0;
    const qreal bottom = rect.bottom() + 1;

    const GraphRow *graph = model->graphAt(row);
    if (!graph) {
        // "Uncommitted changes": an open circle, joined to the newest commit when that is HEAD.
        const QColor color = laneColor(0);
        painter->setPen(QPen(color, 2));
        if (model->headIsFirst())
            painter->drawLine(QPointF(laneX(0), middle), QPointF(laneX(0), bottom));
        painter->setBrush(QApplication::palette().color(QPalette::Base));
        painter->drawEllipse(QPointF(laneX(0), middle), 4.5, 4.5);
        painter->restore();
        return;
    }

    for (const GraphLine &line : graph->lines) {
        const qreal y1 = line.upper ? top : middle;
        const qreal y2 = line.upper ? middle : bottom;
        const qreal x1 = laneX(line.from);
        const qreal x2 = laneX(line.to);
        painter->setPen(QPen(laneColor(line.color), 2));
        painter->setBrush(Qt::NoBrush);
        if (line.from == line.to) {
            painter->drawLine(QPointF(x1, y1), QPointF(x2, y2));
        } else {
            // A soft S-curve from one lane to the other.
            QPainterPath path(QPointF(x1, y1));
            path.cubicTo(QPointF(x1, (y1 + y2) / 2), QPointF(x2, (y1 + y2) / 2), QPointF(x2, y2));
            painter->drawPath(path);
        }
    }
    // The line coming down from the "Uncommitted changes" row above.
    if (row == 1 && model->hasWorkingRow() && model->headIsFirst()) {
        painter->setPen(QPen(laneColor(graph->color), 2));
        painter->drawLine(QPointF(laneX(graph->lane), top), QPointF(laneX(graph->lane), middle));
    }

    painter->setPen(Qt::NoPen);
    painter->setBrush(laneColor(graph->color));
    painter->drawEllipse(QPointF(laneX(graph->lane), middle), 4.5, 4.5);
    painter->restore();
}

void HistoryDelegate::paintDescription(QPainter *painter, const QStyleOptionViewItem &option,
                                       const HistoryModel *model, int row) const
{
    painter->save();
    painter->setClipRect(option.rect);
    painter->setRenderHint(QPainter::Antialiasing);

    const bool selected = option.state & QStyle::State_Selected;
    const QColor ink = option.palette.color(selected ? QPalette::HighlightedText : QPalette::Text);
    const bool dark = Theme::isDark();
    // Without the Graph column (search results) the text would touch the edge of the table.
    const auto *view = qobject_cast<const QTreeView *>(option.widget);
    int x = option.rect.left() + (view && view->isColumnHidden(HistoryModel::Graph) ? 12 : 4);
    const int centerY = option.rect.center().y();

    QFont small = option.font;
    small.setPointSizeF(option.font.pointSizeF() * 0.88);
    const QFontMetrics smallMetrics(small);

    if (const Commit *commit = model->commitAt(row)) {
        painter->setFont(small);
        for (const RefLabel &ref : commit->refs) {
            QColor fill, text, edge;
            switch (ref.kind) {
            case RefLabel::Kind::RemoteBranch:
                fill = dark ? QColor(0x1f, 0x2a, 0x3a) : QColor(0xe6, 0xf0, 0xfb);
                text = dark ? QColor(0x9c, 0xc4, 0xff) : QColor(0x1d, 0x4f, 0x8a);
                edge = dark ? QColor(0x2c, 0x3d, 0x57) : QColor(0xb9, 0xd2, 0xee);
                break;
            case RefLabel::Kind::Tag:
                fill = dark ? QColor(0x3a, 0x30, 0x14) : QColor(0xfd, 0xf1, 0xcf);
                text = dark ? QColor(0xff, 0xdc, 0x8a) : QColor(0x6b, 0x4a, 0x00);
                edge = dark ? QColor(0x5a, 0x49, 0x1c) : QColor(0xea, 0xd3, 0x8c);
                break;
            default:
                fill = dark ? QColor(0x22, 0x30, 0x2b) : QColor(0xe8, 0xf3, 0xee);
                text = dark ? QColor(0x7f, 0xe0, 0xb0) : QColor(0x17, 0x57, 0x3e);
                edge = dark ? QColor(0x2f, 0x4a, 0x3e) : QColor(0xb9, 0xd8, 0xc9);
                break;
            }
            QFont labelFont = small;
            labelFont.setBold(ref.current); // the checked-out branch stands out
            painter->setFont(labelFont);
            const QFontMetrics metrics(labelFont);
            const QRect box(x, centerY - metrics.height() / 2 - 1, metrics.horizontalAdvance(ref.name) + 12,
                            metrics.height() + 2);
            painter->setPen(edge);
            painter->setBrush(fill);
            painter->drawRoundedRect(QRectF(box).adjusted(0.5, 0.5, -0.5, -0.5), 3, 3);
            painter->setPen(text);
            painter->drawText(box, Qt::AlignCenter, ref.name);
            x = box.right() + 7;
        }
    }

    painter->setFont(option.font);
    painter->setPen(ink);
    const QRect textRect(x, option.rect.top(), option.rect.right() - x - 4, option.rect.height());
    if (textRect.width() > 10) {
        const QString text = model->index(row, HistoryModel::Description).data().toString();
        painter->drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter,
                          option.fontMetrics.elidedText(text, Qt::ElideRight, textRect.width()));
    }
    painter->restore();
}

} // namespace vetka
