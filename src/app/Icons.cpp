#include "Icons.h"

#include <QGuiApplication>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>

namespace vetka {

void paintGlyph(QPainter *painter, const QRectF &rect, Glyph glyph, const QColor &color)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    // Every glyph is designed on a 24 x 24 grid and scaled to the space it gets.
    const qreal side = qMin(rect.width(), rect.height());
    painter->translate(rect.center().x() - side / 2, rect.center().y() - side / 2);
    painter->scale(side / 24.0, side / 24.0);
    painter->setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);

    switch (glyph) {
    case Glyph::Local: // a monitor
        painter->drawRoundedRect(QRectF(3, 4, 18, 12), 1.5, 1.5);
        painter->drawLine(QPointF(12, 16), QPointF(12, 20));
        painter->drawLine(QPointF(8, 20), QPointF(16, 20));
        break;
    case Glyph::Remote: { // a cloud: the outline of three circles and a base
        QPainterPath cloud;
        cloud.setFillRule(Qt::WindingFill);
        cloud.addEllipse(QRectF(2.5, 10, 8, 8));
        cloud.addEllipse(QRectF(7, 5, 10, 10));
        cloud.addEllipse(QRectF(13.5, 10, 8, 8));
        cloud.addRect(QRectF(6.5, 13, 11, 5));
        painter->drawPath(cloud.simplified());
        break;
    }
    case Glyph::Clone: // an arrow into a tray
        painter->drawLine(QPointF(12, 4), QPointF(12, 14));
        painter->drawPolyline(QPolygonF({QPointF(8, 10), QPointF(12, 14), QPointF(16, 10)}));
        painter->drawPolyline(
            QPolygonF({QPointF(4, 15), QPointF(4, 19.5), QPointF(20, 19.5), QPointF(20, 15)}));
        break;
    case Glyph::Add: // a folder
    case Glyph::FileManager:
        painter->drawPolygon(QPolygonF({QPointF(3, 6), QPointF(9, 6), QPointF(11, 8.5), QPointF(21, 8.5),
                                        QPointF(21, 19), QPointF(3, 19)}));
        break;
    case Glyph::Create: // a plus
        painter->drawLine(QPointF(12, 5), QPointF(12, 19));
        painter->drawLine(QPointF(5, 12), QPointF(19, 12));
        break;
    case Glyph::Refresh: // an open circle with an arrow head
        painter->drawArc(QRectF(5, 5, 14, 14), 50 * 16, 280 * 16);
        painter->drawPolyline(QPolygonF({QPointF(18.5, 3.5), QPointF(18.5, 8), QPointF(14, 8)}));
        break;
    case Glyph::Scan: // a magnifier
        painter->drawEllipse(QRectF(4, 4, 11, 11));
        painter->drawLine(QPointF(13.6, 13.6), QPointF(20, 20));
        break;
    case Glyph::Terminal:
        painter->drawRoundedRect(QRectF(3, 5, 18, 14), 1.5, 1.5);
        painter->drawPolyline(QPolygonF({QPointF(7, 9.5), QPointF(10, 12), QPointF(7, 14.5)}));
        painter->drawLine(QPointF(12, 15), QPointF(16, 15));
        break;
    }
    painter->restore();
}

void paintRepositoryBadge(QPainter *painter, const QRectF &rect, const QColor &fill, const QColor &ink)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const qreal side = qMin(rect.width(), rect.height());
    painter->translate(rect.center().x() - side / 2, rect.center().y() - side / 2);
    painter->scale(side / 24.0, side / 24.0);

    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    painter->drawEllipse(QRectF(0, 0, 24, 24));

    // A small branch: a trunk with one side branch, the same idea as the app icon.
    painter->setPen(QPen(ink, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    painter->drawLine(QPointF(9, 8), QPointF(9, 16));
    QPainterPath side_branch(QPointF(9, 14.5));
    side_branch.cubicTo(QPointF(9, 11.5), QPointF(15, 12.5), QPointF(15, 9.5));
    painter->drawPath(side_branch);
    painter->setPen(Qt::NoPen);
    painter->setBrush(ink);
    painter->drawEllipse(QPointF(9, 7.2), 1.9, 1.9);
    painter->drawEllipse(QPointF(9, 16.8), 1.9, 1.9);
    painter->drawEllipse(QPointF(15, 8.4), 1.9, 1.9);
    painter->restore();
}

namespace {

// Tells Qt how to draw an icon on demand. In C# terms: a small class behind QIcon whose
// "paint" method is called whenever a button needs its picture.
class LineIconEngine : public QIconEngine {
public:
    explicit LineIconEngine(Glyph glyph) : m_glyph(glyph) {}

    void paint(QPainter *painter, const QRect &rect, QIcon::Mode mode, QIcon::State) override
    {
        const QPalette palette = QGuiApplication::palette();
        QColor color = palette.color(QPalette::Active, QPalette::ButtonText);
        if (mode == QIcon::Disabled)
            color = palette.color(QPalette::Disabled, QPalette::ButtonText);
        else if (mode == QIcon::Selected)
            color = palette.color(QPalette::Active, QPalette::HighlightedText);
        paintGlyph(painter, rect, m_glyph, color);
    }

    QPixmap pixmap(const QSize &size, QIcon::Mode mode, QIcon::State state) override
    {
        QPixmap pixmap(size);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        paint(&painter, QRect(QPoint(0, 0), size), mode, state);
        return pixmap;
    }

    QIconEngine *clone() const override { return new LineIconEngine(m_glyph); }

private:
    Glyph m_glyph;
};

} // namespace

QIcon lineIcon(Glyph glyph)
{
    return QIcon(new LineIconEngine(glyph)); // QIcon takes ownership of the engine
}

} // namespace vetka
