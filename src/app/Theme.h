#pragma once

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

private:
    static void applyMode(Mode mode);
    static void applyPalette(bool dark);
};

} // namespace vetka
