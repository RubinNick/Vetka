#include "MainWindow.h"
#include "Theme.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Vetka"));
    QApplication::setOrganizationName(QStringLiteral("Vetka"));
    QApplication::setApplicationVersion(QStringLiteral(VETKA_VERSION));

    vetka::Theme::apply(app);

    vetka::MainWindow window;
    window.show();

    // "vetka <folder>" opens that repository right away.
    const QStringList arguments = app.arguments();
    if (arguments.size() > 1)
        window.openRepository(arguments.at(1));

    return app.exec();
}
