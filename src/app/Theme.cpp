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

QColor Theme::accent()
{
    return s_dark ? QColor(0x4f, 0xc0, 0x8a) : QColor(0x1c, 0x6b, 0x4c);
}

QColor Theme::border()
{
    return s_dark ? QColor(0x26, 0x2d, 0x30) : QColor(0xdf, 0xe5, 0xe2);
}

void Theme::applyPalette(bool dark)
{
    s_dark = dark;
    const QColor accentColor = accent();
    QPalette p;
    if (dark) {
        p.setColor(QPalette::Window, QColor(0x15, 0x19, 0x1a));
        p.setColor(QPalette::WindowText, QColor(0xe4, 0xe9, 0xe7));
        p.setColor(QPalette::Base, QColor(0x10, 0x13, 0x14));
        p.setColor(QPalette::AlternateBase, QColor(0x1a, 0x1f, 0x21));
        p.setColor(QPalette::Text, QColor(0xe4, 0xe9, 0xe7));
        p.setColor(QPalette::Button, QColor(0x1f, 0x26, 0x28));
        p.setColor(QPalette::ButtonText, QColor(0xe4, 0xe9, 0xe7));
        p.setColor(QPalette::ToolTipBase, QColor(0x1f, 0x26, 0x28));
        p.setColor(QPalette::ToolTipText, QColor(0xe4, 0xe9, 0xe7));
        p.setColor(QPalette::PlaceholderText, QColor(0x8c, 0x9a, 0x95));
        p.setColor(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));
        p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x6f, 0x7d, 0x77));
        p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x6f, 0x7d, 0x77));
        p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x6f, 0x7d, 0x77));
    } else {
        p.setColor(QPalette::Window, QColor(0xff, 0xff, 0xff));
        p.setColor(QPalette::WindowText, QColor(0x1d, 0x26, 0x23));
        p.setColor(QPalette::Base, QColor(0xff, 0xff, 0xff));
        p.setColor(QPalette::AlternateBase, QColor(0xf5, 0xf7, 0xf6));
        p.setColor(QPalette::Text, QColor(0x1d, 0x26, 0x23));
        p.setColor(QPalette::Button, QColor(0xf5, 0xf7, 0xf6));
        p.setColor(QPalette::ButtonText, QColor(0x1d, 0x26, 0x23));
        p.setColor(QPalette::ToolTipBase, QColor(0xff, 0xff, 0xff));
        p.setColor(QPalette::ToolTipText, QColor(0x1d, 0x26, 0x23));
        p.setColor(QPalette::PlaceholderText, QColor(0x7a, 0x86, 0x80));
        p.setColor(QPalette::HighlightedText, QColor(0x1d, 0x26, 0x23));
        p.setColor(QPalette::Disabled, QPalette::Text, QColor(0x9a, 0xa5, 0xa0));
        p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x9a, 0xa5, 0xa0));
        p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x9a, 0xa5, 0xa0));
    }
    // Selected rows and selected text get a soft green tint, with the normal text colour on top.
    p.setColor(QPalette::Highlight, dark ? QColor(0x22, 0x44, 0x38) : QColor(0xd3, 0xea, 0xdf));
    p.setColor(QPalette::Link, accentColor);
    QApplication::setPalette(p);
    qApp->setStyleSheet(styleSheet(dark));
}

// Rules for Vetka's own bars and buttons. They are matched by object name (the "#Name" part),
// so ordinary dialogs and lists keep the standard look.
QString Theme::styleSheet(bool dark)
{
    QString css = QStringLiteral(R"(
#TopBar { background: @top; border: 0; border-bottom: 1px solid @line; }
#ToolStrip { background: @panel; border: 0; border-bottom: 1px solid @line; }
#StatusStrip { background: @panel; border: 0; border-top: 1px solid @line; }
#SidePanel { background: @side; border: 0; border-right: 1px solid @line; }
#Divider { background: @btnline; border: 0; }

QTabBar#RepoTabs { background: transparent; border: 0; }
QTabBar#RepoTabs::tab { background: transparent; color: @muted; border: 0; border-radius: 6px;
    padding: 5px 6px 5px 12px; margin: 0 2px; }
QTabBar#RepoTabs::tab:hover { background: @hover; }
QTabBar#RepoTabs::tab:selected { background: @tab; color: @tabtext; }

QToolButton#TopButton, QToolButton#TabClose, QToolButton#Flat {
    background: transparent; border: 0; border-radius: 5px; color: @muted; padding: 4px 8px; }
QToolButton#TabClose { padding: 0 4px; }
QToolButton#TopButton:hover, QToolButton#TabClose:hover, QToolButton#Flat:hover {
    background: @hover; color: @text; }
QToolButton#Flat:disabled { color: @off; }
QToolButton#TopButton::menu-indicator { image: none; }

QPushButton#Tool, QPushButton#Primary, QToolButton#Picker {
    background: @btn; color: @text; border: 1px solid @btnline; border-radius: 5px; padding: 5px 12px; }
QPushButton#Tool:hover, QToolButton#Picker:hover { border-color: @accent; }
QPushButton#Tool:pressed { background: @hover; }
QPushButton#Tool:disabled { color: @off; }
QPushButton#Primary { background: @primary; border-color: @primary; color: #ffffff; font-weight: 600; }
QPushButton#Primary:hover { background: @primaryhover; }
QPushButton#Primary:disabled { background: @btn; border-color: @btnline; color: @off; }

QTreeWidget#Side { background: @side; border: 0; border-right: 1px solid @line; outline: 0; }
QTreeWidget#Side::item { padding: 4px 6px; border-radius: 4px; color: @sidetext; }
QTreeWidget#Side::item:selected { background: @primary; color: #ffffff; }
QTreeWidget#Side::item:disabled { color: @off; }
QTreeWidget#Side::branch { background: transparent; }
QTreeWidget#Side::branch:selected { background: @primary; }

QTreeView#History { background: @window; border: 0; outline: 0; }
QTreeView#History QHeaderView::section { background: @panel; color: @quiet; border: 0;
    border-bottom: 1px solid @line; padding: 4px 6px; }
QListWidget#Files { background: @side; border: 0; outline: 0; }
#PanelHeader { background: @panel; border: 0; border-top: 1px solid @line; border-bottom: 1px solid @line; }
QLabel#PanelTitle { background: @panel; border: 0; border-bottom: 1px solid @line; padding: 7px 12px; }
QPlainTextEdit#Diff { background: @window; border: 0; }
QPlainTextEdit#Message { background: @field; color: @text; border: 1px solid @btnline; border-radius: 4px;
    padding: 4px 6px; }
QPlainTextEdit#Message:focus { border-color: @accent; }
QPushButton#Small { background: @btn; color: @text; border: 1px solid @btnline; border-radius: 3px;
    padding: 2px 9px; }
QPushButton#Small:hover { border-color: @accent; }
QCheckBox::indicator { width: 11px; height: 11px; border: 1px solid @btnline; border-radius: 3px;
    background: @field; }
QCheckBox::indicator:hover { border-color: @accent; }
QCheckBox::indicator:checked { background: @primary; border: 3px double @field; }
QPushButton#BlockButton { background: @btn; color: @text; border: 1px solid @btnline; border-radius: 3px;
    padding: 0px 7px; font-size: 11px; }
QPushButton#BlockButton:hover { border-color: @accent; }
QPushButton#Small:disabled { color: @off; }
QSplitter::handle { background: @line; }
QToolButton#Picker { text-align: left; }
QToolButton#Picker::menu-indicator { image: none; }

QLineEdit#Search { background: @field; color: @text; border: 1px solid @btnline; border-radius: 4px;
    padding: 6px 10px; }
QLineEdit#Search:focus { border-color: @accent; }
#SideBox { background: @side; border: 0; border-right: 1px solid @line; }
#SideBox QTreeWidget#Side { border-right: 0; }
QLineEdit#SideFilter { background: @field; color: @text; border: 1px solid @btnline; border-radius: 4px;
    padding: 4px 8px; }
QLineEdit#SideFilter:focus { border-color: @accent; }

QLabel#LoginCode { background: @field; border: 1px solid @btnline; border-radius: 6px; }
QLabel#FlowTitle { font-size: 15px; font-weight: 600; }
QLabel#FlowHeading { font-weight: 600; }
QLabel#FlowNote { color: @quiet; }
QLabel#FlowSection { color: @quiet; font-size: 11px; font-weight: 600; padding-top: 4px; }
QLabel#FlowProblem { color: @problem; }
QFrame#FlowCard { border: 1px solid @line; border-radius: 6px; background: @panel; }
QFrame#FlowFinish { border: 1px solid @primary; border-radius: 6px; background: @panel; }
QLabel#PullBranch { background: @btn; border: 1px solid @btnline; border-radius: 4px; padding: 1px 7px; }
QLabel#PullGood, QLabel#PullWarn, QLabel#PullBad, QLabel#PullQuiet { border-radius: 9px; padding: 2px 9px; }
QLabel#PullGood { background: @goodback; color: @goodtext; }
QLabel#PullWarn { background: @warnback; color: @warntext; }
QLabel#PullBad { background: @badback; color: @problem; }
QLabel#PullQuiet { background: @hover; color: @muted; }
QLabel#PullNotice { background: @warnback; color: @warntext; border-radius: 4px; padding: 6px 10px; }
QListWidget#PullList { border: 0; border-right: 1px solid @line; }
QFrame#PullLine { color: @line; }
QToolButton#SegLeft, QToolButton#SegRight {
    background: transparent; color: @muted; border: 1px solid @btnline; padding: 5px 14px; }
QToolButton#SegLeft { border-top-left-radius: 5px; border-bottom-left-radius: 5px; border-right: 0; }
QToolButton#SegRight { border-top-right-radius: 5px; border-bottom-right-radius: 5px; }
QToolButton#SegLeft:checked, QToolButton#SegRight:checked {
    background: @primary; border-color: @primary; color: #ffffff; }
)");
    const QList<QPair<QString, QString>> colors = dark
        ? QList<QPair<QString, QString>>{
              {QStringLiteral("@primaryhover"), QStringLiteral("#32906b")},
              {QStringLiteral("@problem"), QStringLiteral("#ff9d8a")},
              {QStringLiteral("@goodback"), QStringLiteral("#1d3a2c")},
              {QStringLiteral("@goodtext"), QStringLiteral("#7bdca9")},
              {QStringLiteral("@warnback"), QStringLiteral("#3d2f16")},
              {QStringLiteral("@warntext"), QStringLiteral("#ffcf80")},
              {QStringLiteral("@badback"), QStringLiteral("#45221e")},
              {QStringLiteral("@primary"), QStringLiteral("#2a7d5c")},
              {QStringLiteral("@panel"), QStringLiteral("#1a1f21")},
              {QStringLiteral("@sidetext"), QStringLiteral("#c9d3cf")},
              {QStringLiteral("@side"), QStringLiteral("#171c1d")},
              {QStringLiteral("@window"), QStringLiteral("#15191a")},
              {QStringLiteral("@quiet"), QStringLiteral("#8c9a95")},
              {QStringLiteral("@top"), QStringLiteral("#101314")},
              {QStringLiteral("@field"), QStringLiteral("#101314")},
              {QStringLiteral("@line"), QStringLiteral("#262d30")},
              {QStringLiteral("@btnline"), QStringLiteral("#2f383b")},
              {QStringLiteral("@btn"), QStringLiteral("#1f2628")},
              {QStringLiteral("@hover"), QStringLiteral("#232b2d")},
              {QStringLiteral("@tabtext"), QStringLiteral("#ffffff")},
              {QStringLiteral("@tab"), QStringLiteral("#22302b")},
              {QStringLiteral("@muted"), QStringLiteral("#b9c6c1")},
              {QStringLiteral("@text"), QStringLiteral("#e4e9e7")},
              {QStringLiteral("@off"), QStringLiteral("#6f7d77")},
              {QStringLiteral("@accent"), QStringLiteral("#4fc08a")}}
        : QList<QPair<QString, QString>>{
              {QStringLiteral("@primaryhover"), QStringLiteral("#237a58")},
              {QStringLiteral("@problem"), QStringLiteral("#b3261e")},
              {QStringLiteral("@goodback"), QStringLiteral("#dcf1e6")},
              {QStringLiteral("@goodtext"), QStringLiteral("#155c40")},
              {QStringLiteral("@warnback"), QStringLiteral("#fbeed2")},
              {QStringLiteral("@warntext"), QStringLiteral("#7a4e00")},
              {QStringLiteral("@badback"), QStringLiteral("#fbdfdb")},
              {QStringLiteral("@primary"), QStringLiteral("#1c6b4c")},
              {QStringLiteral("@panel"), QStringLiteral("#f5f7f6")},
              {QStringLiteral("@sidetext"), QStringLiteral("#2c3833")},
              {QStringLiteral("@side"), QStringLiteral("#f5f7f6")},
              {QStringLiteral("@window"), QStringLiteral("#ffffff")},
              {QStringLiteral("@quiet"), QStringLiteral("#66736e")},
              {QStringLiteral("@top"), QStringLiteral("#e6ebe8")},
              {QStringLiteral("@field"), QStringLiteral("#ffffff")},
              {QStringLiteral("@line"), QStringLiteral("#dfe5e2")},
              {QStringLiteral("@btnline"), QStringLiteral("#c9d2ce")},
              {QStringLiteral("@btn"), QStringLiteral("#ffffff")},
              {QStringLiteral("@hover"), QStringLiteral("#dde4e0")},
              {QStringLiteral("@tabtext"), QStringLiteral("#1d2623")},
              {QStringLiteral("@tab"), QStringLiteral("#ffffff")},
              {QStringLiteral("@muted"), QStringLiteral("#3d4a45")},
              {QStringLiteral("@text"), QStringLiteral("#1d2623")},
              {QStringLiteral("@off"), QStringLiteral("#9aa5a0")},
              {QStringLiteral("@accent"), QStringLiteral("#1c6b4c")}};
    for (const auto &color : colors)
        css.replace(color.first, color.second);
    return css;
}

} // namespace vetka
