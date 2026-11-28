#include "Theme.h"

#include <QApplication>
#include <QPalette>
#include <QSettings>
#include <QStyleFactory>
#include <QStyleHints>

namespace vetka {

namespace {

const char SettingsKey[] = "appearance/theme";
Theme::Mode s_mode = Theme::Mode::System;
bool s_dark = false;
// Remembered before Vetka sets its own colours, for Qt versions that cannot ask the system.
bool s_systemDarkAtStart = false;

Theme::Mode modeFromString(const QString &text)
{
    if (text == QLatin1String("light"))
        return Theme::Mode::Light;
    if (text == QLatin1String("dark"))
        return Theme::Mode::Dark;
    return Theme::Mode::System;
}

QString modeToString(Theme::Mode mode)
{
    switch (mode) {
    case Theme::Mode::Light:
        return QStringLiteral("light");
    case Theme::Mode::Dark:
        return QStringLiteral("dark");
    case Theme::Mode::System:
        break;
    }
    return QStringLiteral("system");
}

} // namespace

void Theme::init(QApplication &app)
{
    const QPalette initial = QGuiApplication::palette();
    s_systemDarkAtStart =
        initial.color(QPalette::Window).lightness() < initial.color(QPalette::WindowText).lightness();

    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    s_mode = modeFromString(QSettings().value(QLatin1String(SettingsKey)).toString());
    applyMode(s_mode);

#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    // The user switched the operating system between light and dark while Vetka is open.
    QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, &app, [] {
        if (s_mode == Mode::System)
            applyPalette(systemPrefersDark());
    });
#endif
}

Theme::Mode Theme::mode()
{
    return s_mode;
}

void Theme::setMode(Mode mode)
{
    s_mode = mode;
    QSettings().setValue(QLatin1String(SettingsKey), modeToString(mode));
    applyMode(mode);
}

bool Theme::isDark()
{
    return s_dark;
}

bool Theme::systemPrefersDark()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    return s_systemDarkAtStart;
#endif
}

void Theme::applyMode(Mode mode)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    // Also switches the parts the system draws, such as the window title bar on Windows.
    // "Unknown" hands the decision back to the operating system.
    QGuiApplication::styleHints()->setColorScheme(mode == Mode::Dark    ? Qt::ColorScheme::Dark
                                                  : mode == Mode::Light ? Qt::ColorScheme::Light
                                                                        : Qt::ColorScheme::Unknown);
#endif
    applyPalette(mode == Mode::System ? systemPrefersDark() : mode == Mode::Dark);
}

void Theme::applyPalette(bool dark)
{
    s_dark = dark;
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
    QApplication::setPalette(p);
}

} // namespace vetka
