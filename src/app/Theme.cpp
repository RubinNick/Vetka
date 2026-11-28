#include "Theme.h"

#include <QApplication>
#include <QPalette>
#include <QStyleFactory>
#include <QStyleHints>

namespace vetka {

bool Theme::systemPrefersDark()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    // Older Qt: guess from the default window colour.
    const QPalette palette = QGuiApplication::palette();
    return palette.color(QPalette::Window).lightness() < palette.color(QPalette::WindowText).lightness();
#endif
}

void Theme::apply(QApplication &app)
{
    apply(app, systemPrefersDark());
}

void Theme::apply(QApplication &app, bool dark)
{
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));

    const QColor accent = dark ? QColor(0x4f, 0xc0, 0x8a) : QColor(0x1c, 0x6b, 0x4c);
    QPalette p;
    if (dark) {
        p.setColor(QPalette::Window, QColor(0x1b, 0x20, 0x1d));
        p.setColor(QPalette::WindowText, QColor(0xe6, 0xec, 0xe8));
        p.setColor(QPalette::Base, QColor(0x14, 0x18, 0x16));
        p.setColor(QPalette::AlternateBase, QColor(0x1f, 0x25, 0x22));
        p.setColor(QPalette::Text, QColor(0xe6, 0xec, 0xe8));
        p.setColor(QPalette::Button, QColor(0x26, 0x2d, 0x29));
        p.setColor(QPalette::ButtonText, QColor(0xe6, 0xec, 0xe8));
        p.setColor(QPalette::ToolTipBase, QColor(0x26, 0x2d, 0x29));
        p.setColor(QPalette::ToolTipText, QColor(0xe6, 0xec, 0xe8));
        p.setColor(QPalette::PlaceholderText, QColor(0x8a, 0x97, 0x90));
        p.setColor(QPalette::HighlightedText, QColor(0x0e, 0x14, 0x11));
        p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x6f, 0x7a, 0x74));
        p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x6f, 0x7a, 0x74));
        p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x6f, 0x7a, 0x74));
    } else {
        p.setColor(QPalette::Window, QColor(0xf3, 0xf5, 0xf3));
        p.setColor(QPalette::WindowText, QColor(0x18, 0x21, 0x1c));
        p.setColor(QPalette::Base, QColor(0xff, 0xff, 0xff));
        p.setColor(QPalette::AlternateBase, QColor(0xf0, 0xf3, 0xf0));
        p.setColor(QPalette::Text, QColor(0x18, 0x21, 0x1c));
        p.setColor(QPalette::Button, QColor(0xe9, 0xed, 0xea));
        p.setColor(QPalette::ButtonText, QColor(0x18, 0x21, 0x1c));
        p.setColor(QPalette::ToolTipBase, QColor(0xff, 0xff, 0xff));
        p.setColor(QPalette::ToolTipText, QColor(0x18, 0x21, 0x1c));
        p.setColor(QPalette::PlaceholderText, QColor(0x7a, 0x86, 0x80));
        p.setColor(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));
        p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x9a, 0xa4, 0x9e));
        p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x9a, 0xa4, 0x9e));
        p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x9a, 0xa4, 0x9e));
    }
    p.setColor(QPalette::Highlight, accent);
    p.setColor(QPalette::Link, accent);
    app.setPalette(p);
}

} // namespace vetka
