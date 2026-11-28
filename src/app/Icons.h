#pragma once

#include <QIcon>

class QPainter;

namespace vetka {

// Vetka's own line icons. They are drawn by code in the current text colour, so they stay sharp
// at any size and follow the light and dark theme without separate image files.
enum class Glyph {
    Local,
    Remote,
    Clone,
    Add,
    Create,
    Refresh,
    Scan,
    Terminal,
    FileManager,
};

QIcon lineIcon(Glyph glyph);
void paintGlyph(QPainter *painter, const QRectF &rect, Glyph glyph, const QColor &color);

// The round badge shown in front of every repository in the list.
void paintRepositoryBadge(QPainter *painter, const QRectF &rect, const QColor &fill, const QColor &ink);

} // namespace vetka
