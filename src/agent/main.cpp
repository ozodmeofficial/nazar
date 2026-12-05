// Nazar Agent — o'quvchi kompyuteri uchun.
//
//   nazar-agent                       — oddiy ishga tushirish (birinchi marta kalit so'raladi)
//   nazar-agent --key XXXX-XXXX-...   — kalitni buyruq qatoridan o'rnatish (ommaviy o'rnatish uchun)
//   nazar-agent --reset-key           — kalitni o'chirib, qayta so'rash
//   nazar-agent --autostart on|off
#include "agent/agentapp.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QLockFile>
#include <QStandardPaths>

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("Nazar Agent"));
    QApplication::setOrganizationName(QStringLiteral("Nazar"));
    QApplication::setApplicationVersion(QStringLiteral(NAZAR_VERSION));
    QApplication::setQuitOnLastWindowClosed(false);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Nazar — o'quvchi agenti"));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption keyOpt(QStringLiteral("key"), QStringLiteral("Sinf kaliti"), QStringLiteral("kalit"));
    QCommandLineOption resetOpt(QStringLiteral("reset-key"), QStringLiteral("Saqlangan kalitni o'chirish"));
    QCommandLineOption autostartOpt(QStringLiteral("autostart"), QStringLiteral("Avtomatik ishga tushish: on|off"),
                                    QStringLiteral("on|off"));
    QCommandLineOption portOpt(QStringLiteral("port"), QStringLiteral("TCP port (standart 47800)"),
                               QStringLiteral("port"));
    parser.addOptions({keyOpt, resetOpt, autostartOpt, portOpt});
    parser.process(app);

    // Bitta nusxa
    const QString lockDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    QLockFile lock(QDir(lockDir).filePath(QStringLiteral("nazar-agent.lock")));
    if (!lock.tryLock(200))
        return 0;

    nazar::AgentOptions options;
    options.classKey = parser.value(keyOpt);
    options.resetKey = parser.isSet(resetOpt);
    if (parser.isSet(autostartOpt))
        options.autostart = parser.value(autostartOpt) == QLatin1String("off") ? 0 : 1;
    if (parser.isSet(portOpt))
        options.port = static_cast<quint16>(parser.value(portOpt).toUInt());

    nazar::AgentApp agent;
    if (!agent.initialize(options))
        return 1;
    return app.exec();
}
