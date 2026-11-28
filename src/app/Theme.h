#pragma once

#include <QColor>
#include <QString>

class QApplication;

namespace vetka {

// Vetka's own look, the same on Windows, macOS and Linux, in a light and a dark variant.
class Theme {
public:
    enum class Mode {
        System, // follow the operating system, also when it changes while Vetka runs
        Light,
        Dark,
    };

    // Call once at startup: applies the saved choice and starts following the system.
    static void init(QApplication &app);

    static Mode mode();
    // Applies the choice right away and remembers it for the next start.
    static void setMode(Mode mode);

    // True when the dark variant is showing now.
    static bool isDark();
    static bool systemPrefersDark();

    // The green used for the selected item, the Commit button and links.
    static QColor accent();
    // The line between panels.
    static QColor border();

private:
    static void applyMode(Mode mode);
    static void applyPalette(bool dark);
    static QString styleSheet(bool dark);
};

} // namespace vetka
