#pragma once

class QApplication;

namespace vetka {

// Vetka's own look, the same on Windows, macOS and Linux, in a light and a dark variant.
class Theme {
public:
    // Applies the variant that matches the system setting.
    static void apply(QApplication &app);
    static void apply(QApplication &app, bool dark);
    static bool systemPrefersDark();
};

} // namespace vetka
