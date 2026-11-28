#include "RepoListDelegate.h"

#include "Icons.h"
#include "Theme.h"

#include <QApplication>
#include <QDir>
#include <QPainter>

namespace vetka {

namespace {

constexpr int Margin = 10;
constexpr int Badge = 28;
constexpr int BadgeGap = 12;
constexpr int RowGap = 5;
constexpr int ChipPadX = 7;
constexpr int ChipPadY = 2;
constexpr int ChipGap = 8;

QFont nameFont(const QFont &base)
{
    QFont font = base;
    font.setPointSizeF(base.pointSizeF() * 1.15);
    return font;
}

QFont smallFont(const QFont &base)
{
    QFont font = base;
    font.setPointSizeF(base.pointSizeF() * 0.9);
    return font;
}

// Draws a rounded label and returns the x position right after it.
int drawChip(QPainter *painter, int x, int centerY, const QString &text, const QColor &fill,
             const QColor &ink)
{
    const QFontMetrics metrics(painter->font());
    const QRect box(x, centerY - metrics.height() / 2 - ChipPadY,
                    metrics.horizontalAdvance(text) + 2 * ChipPadX, metrics.height() + 2 * ChipPadY);
    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    painter->drawRoundedRect(box, 4, 4);
    painter->setPen(ink);
    painter->drawText(box, Qt::AlignCenter, text);
    return box.right() + 1 + ChipGap;
}

} // namespace

QSize RepoListDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const
{
    const int height = QFontMetrics(nameFont(option.font)).height()
                       + QFontMetrics(smallFont(option.font)).height() + 2 * ChipPadY + RowGap
                       + 2 * Margin;
    return {200, height};
}

void RepoListDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option,
                             const QModelIndex &index) const
{
    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    opt.text.clear();

    const bool selected = opt.state & QStyle::State_Selected;
    const bool hovered = opt.state & QStyle::State_MouseOver;
    const QPalette &palette = opt.palette;
    const QColor ink = palette.color(QPalette::Text);
    QColor quiet = ink;
    quiet.setAlphaF(0.62f);
    QColor chipFill = ink;
    chipFill.setAlphaF(0.12f);

    // The row background: a soft green tint when selected, a faint one under the pointer.
    if (selected || hovered) {
        QColor back = selected ? Theme::accent() : ink;
        back.setAlphaF(selected ? 0.20f : 0.06f);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(back);
        painter->drawRoundedRect(opt.rect.adjusted(0, 1, 0, -1), 6, 6);
        painter->restore();
    }

    const QString name = index.data(Qt::DisplayRole).toString();
    const QString path = QDir::toNativeSeparators(index.data(RepoListRole::Path).toString());
    const QString branch = index.data(RepoListRole::Branch).toString();
    const QString problem = index.data(RepoListRole::Problem).toString();
    const int changed = index.data(RepoListRole::Changed).toInt();
    const int untracked = index.data(RepoListRole::Untracked).toInt();

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setClipRect(opt.rect);

    const QRect whole = opt.rect.adjusted(Margin + 2, Margin, -Margin, -Margin);
    const QRectF badge(whole.left(), whole.center().y() - Badge / 2.0 + 0.5, Badge, Badge);
    paintRepositoryBadge(painter, badge, Theme::isDark() ? QColor(0x2a, 0x7d, 0x5c) : QColor(0x1c, 0x6b, 0x4c),
                         Qt::white);
    const QRect area = whole.adjusted(Badge + BadgeGap, 0, 0, 0);

    // First line: the name, then how many files wait to be committed.
    const QFont big = nameFont(opt.font);
    const QFontMetrics bigMetrics(big);
    const QRect nameRow(area.left(), area.top(), area.width(), bigMetrics.height());
    painter->setFont(big);
    painter->setPen(ink);
    const QString shownName = bigMetrics.elidedText(name, Qt::ElideRight, area.width() - 160);
    painter->drawText(nameRow, Qt::AlignLeft | Qt::AlignVCenter, shownName);

    const QFont small = smallFont(opt.font);
    const QFontMetrics smallMetrics(small);
    painter->setFont(small);
    int x = nameRow.left() + bigMetrics.horizontalAdvance(shownName) + ChipGap + 2;
    const bool dark = Theme::isDark();
    if (changed > 0) {
        // Amber: files that are modified, staged or in conflict.
        x = drawChip(painter, x, nameRow.center().y(), tr("%n changed", nullptr, changed),
                     dark ? QColor(0x8a, 0x5a, 0x12) : QColor(0xf6, 0xd9, 0x9a),
                     dark ? QColor(0xff, 0xe9, 0xc2) : QColor(0x5b, 0x3a, 0x00));
    }
    if (untracked > 0) {
        // Violet: files git does not know yet.
        drawChip(painter, x, nameRow.center().y(), tr("%n new", nullptr, untracked),
                 dark ? QColor(0x4d, 0x3f, 0x8f) : QColor(0xdc, 0xd5, 0xf7),
                 dark ? QColor(0xe9, 0xe4, 0xff) : QColor(0x34, 0x28, 0x74));
    }

    // Second line: the branch as a label, then the folder.
    const int secondCenter = nameRow.bottom() + RowGap + ChipPadY + smallMetrics.height() / 2;
    x = area.left();
    if (!problem.isEmpty()) {
        x = drawChip(painter, x, secondCenter, problem,
                     dark ? QColor(0x7a, 0x2b, 0x2b) : QColor(0xf6, 0xcf, 0xcf),
                     dark ? QColor(0xff, 0xdf, 0xdf) : QColor(0x6e, 0x12, 0x12));
    } else if (!branch.isEmpty()) {
        x = drawChip(painter, x, secondCenter, branch, chipFill, ink);
    }
    painter->setPen(quiet);
    const QRect pathRect(x, secondCenter - smallMetrics.height() / 2, area.right() - x,
                         smallMetrics.height());
    if (pathRect.width() > 20) {
        painter->drawText(pathRect, Qt::AlignLeft | Qt::AlignVCenter,
                          smallMetrics.elidedText(path, Qt::ElideMiddle, pathRect.width()));
    }

    painter->restore();
}

} // namespace vetka
