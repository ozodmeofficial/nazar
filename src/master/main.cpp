// Nazar Master — ustoz paneli.
#include "master/mainwindow.h"

#include <QApplication>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Nazar"));
    QApplication::setApplicationDisplayName(QStringLiteral("Nazar"));
    QApplication::setOrganizationName(QStringLiteral("Nazar"));
    QApplication::setApplicationVersion(QStringLiteral(NAZAR_VERSION));

    nazar::MainWindow window;
    if (!window.initialize())
        return 1;
    window.show();
    return app.exec();
}
