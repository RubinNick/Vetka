#include "MainWindow.h"
#include "Theme.h"

#include <QApplication>
#include <QIcon>
#include <QSettings>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Vetka"));
    QApplication::setOrganizationName(QStringLiteral("Vetka"));
    QApplication::setApplicationVersion(QStringLiteral(VETKA_VERSION));

    // Settings live in a plain text file on every system, not in the Windows registry.
    QSettings::setDefaultFormat(QSettings::IniFormat);

    // Lets Linux desktops match the window to vetka.desktop and its icon.
    QGuiApplication::setDesktopFileName(QStringLiteral("vetka"));

    QIcon icon;
    for (int size : {16, 24, 32, 48, 64, 128, 256, 512})
        icon.addFile(QStringLiteral(":/icons/vetka-%1.png").arg(size), QSize(size, size));
    QApplication::setWindowIcon(icon);

    vetka::Theme::init(app);

    vetka::MainWindow window;
    window.show();

    // "vetka <folder>" opens that repository right away.
    const QStringList arguments = app.arguments();
    if (arguments.size() > 1)
        window.openRepository(arguments.at(1));

    return app.exec();
}
