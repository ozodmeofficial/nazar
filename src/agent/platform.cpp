#include "agent/platform.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTextStream>
#include <QUrl>

namespace nazar::platform {

namespace {
const char kAutostartName[] = "NazarAgent";

#if defined(Q_OS_LINUX)
QString desktopFilePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
           + QStringLiteral("/autostart/nazar-agent.desktop");
}
#endif
} // namespace

bool power(const QString& action)
{
#if defined(Q_OS_WIN)
    if (action == QLatin1String("shutdown"))
        return QProcess::startDetached(QStringLiteral("shutdown"), {QStringLiteral("/s"), QStringLiteral("/f"), QStringLiteral("/t"), QStringLiteral("0")});
    if (action == QLatin1String("reboot"))
        return QProcess::startDetached(QStringLiteral("shutdown"), {QStringLiteral("/r"), QStringLiteral("/f"), QStringLiteral("/t"), QStringLiteral("0")});
    if (action == QLatin1String("logoff"))
        return QProcess::startDetached(QStringLiteral("shutdown"), {QStringLiteral("/l"), QStringLiteral("/f")});
#elif defined(Q_OS_LINUX)
    if (action == QLatin1String("shutdown"))
        return QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("poweroff")});
    if (action == QLatin1String("reboot"))
        return QProcess::startDetached(QStringLiteral("systemctl"), {QStringLiteral("reboot")});
    if (action == QLatin1String("logoff")) {
        const QString session = qEnvironmentVariable("XDG_SESSION_ID");
        if (!session.isEmpty())
            return QProcess::startDetached(QStringLiteral("loginctl"), {QStringLiteral("terminate-session"), session});
        return QProcess::startDetached(QStringLiteral("loginctl"), {QStringLiteral("terminate-user"), qEnvironmentVariable("USER")});
    }
#elif defined(Q_OS_MACOS)
    if (action == QLatin1String("shutdown"))
        return QProcess::startDetached(QStringLiteral("osascript"), {QStringLiteral("-e"), QStringLiteral("tell app \"System Events\" to shut down")});
    if (action == QLatin1String("reboot"))
        return QProcess::startDetached(QStringLiteral("osascript"), {QStringLiteral("-e"), QStringLiteral("tell app \"System Events\" to restart")});
    if (action == QLatin1String("logoff"))
        return QProcess::startDetached(QStringLiteral("osascript"), {QStringLiteral("-e"), QStringLiteral("tell app \"System Events\" to log out")});
#endif
    return false;
}

bool setAutostart(bool enabled)
{
    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
#if defined(Q_OS_WIN)
    QSettings run(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                  QSettings::NativeFormat);
    if (enabled)
        run.setValue(QLatin1String(kAutostartName), QStringLiteral("\"%1\"").arg(exe));
    else
        run.remove(QLatin1String(kAutostartName));
    run.sync();
    return run.status() == QSettings::NoError;
#elif defined(Q_OS_LINUX)
    const QString path = desktopFilePath();
    if (!enabled)
        return !QFile::exists(path) || QFile::remove(path);
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    QTextStream out(&f);
    out << "[Desktop Entry]\n"
        << "Type=Application\n"
        << "Name=Nazar Agent\n"
        << "Exec=\"" << exe << "\"\n"
        << "X-GNOME-Autostart-enabled=true\n"
        << "NoDisplay=true\n";
    return true;
#else
    Q_UNUSED(exe);
    Q_UNUSED(enabled);
    return false;
#endif
}

bool isAutostartEnabled()
{
#if defined(Q_OS_WIN)
    QSettings run(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
                  QSettings::NativeFormat);
    return run.contains(QLatin1String(kAutostartName));
#elif defined(Q_OS_LINUX)
    return QFile::exists(desktopFilePath());
#else
    return false;
#endif
}

bool runProgram(const QString& program, const QStringList& args)
{
    if (program.trimmed().isEmpty())
        return false;
    return QProcess::startDetached(program, args);
}

bool openUrl(const QString& url)
{
    const QUrl u = QUrl::fromUserInput(url);
    if (!u.isValid())
        return false;
    return QDesktopServices::openUrl(u);
}

} // namespace nazar::platform
