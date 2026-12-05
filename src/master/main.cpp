// Nazar Master — ustoz paneli.
//
//   nazar-master                         — oddiy ishga tushirish
//   nazar-master --print-key             — sinf kalitini chiqarib, yopilish (skriptlar uchun)
//   nazar-master --screenshot fayl.png   — N ms dan keyin oyna rasmini saqlab yopilish (CI uchun)
#include "common/identity.h"
#include "core/classkey.h"
#include "master/mainwindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QSettings>
#include <QTextStream>
#include <QTimer>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Nazar"));
    QApplication::setApplicationDisplayName(QStringLiteral("Nazar"));
    QApplication::setOrganizationName(QStringLiteral("Nazar"));
    QApplication::setApplicationVersion(QStringLiteral(NAZAR_VERSION));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Nazar — ustoz paneli"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption printKeyOpt(QStringLiteral("print-key"), QStringLiteral("Sinf kalitini chiqarish"));
    QCommandLineOption shotOpt(QStringLiteral("screenshot"), QStringLiteral("Oyna rasmini saqlash"),
                               QStringLiteral("fayl"));
    QCommandLineOption delayOpt(QStringLiteral("screenshot-delay"), QStringLiteral("Kutish (ms)"),
                                QStringLiteral("ms"), QStringLiteral("6000"));
    parser.addOptions({printKeyOpt, shotOpt, delayOpt});
    parser.process(app);

    if (parser.isSet(printKeyOpt)) {
        QSettings settings(QStringLiteral("Nazar"), QStringLiteral("Master"));
        const auto teacher = nazar::identity::loadOrCreate(settings, QStringLiteral("teacher/seed"));
        const auto key = nazar::core::classkey::format(nazar::core::classkey::fingerprint(teacher.pub));
        QTextStream(stdout) << QString::fromStdString(key) << Qt::endl;
        return 0;
    }

    nazar::MainWindow window;
    if (!window.initialize())
        return 1;
    window.show();

    if (parser.isSet(shotOpt)) {
        const QString path = parser.value(shotOpt);
        QTimer::singleShot(parser.value(delayOpt).toInt(), &window, [&window, path] {
            window.grab().save(path);
            QApplication::quit();
        });
    }
    return app.exec();
}
