#include "common/sysinfo.h"

#include <QNetworkInterface>
#include <QSysInfo>

namespace nazar::sysinfo {

QString hostName()
{
    return QSysInfo::machineHostName();
}

QString userName()
{
    QString name = qEnvironmentVariable("USERNAME");
    if (name.isEmpty())
        name = qEnvironmentVariable("USER");
    return name;
}

QString osName()
{
    return QSysInfo::prettyProductName();
}

QStringList macAddresses()
{
    QStringList result;
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        if (iface.flags().testFlag(QNetworkInterface::IsLoopBack))
            continue;
        const auto type = iface.type();
        if (type != QNetworkInterface::Ethernet && type != QNetworkInterface::Wifi)
            continue;
        const QString mac = iface.hardwareAddress().toUpper();
        if (mac.length() != 17 || mac == QLatin1String("00:00:00:00:00:00"))
            continue;
        if (!result.contains(mac))
            result.append(mac);
    }
    return result;
}

QList<QHostAddress> broadcastAddresses()
{
    QList<QHostAddress> result;
    result.append(QHostAddress(QHostAddress::Broadcast));
    const auto interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) || !flags.testFlag(QNetworkInterface::IsRunning)
            || !flags.testFlag(QNetworkInterface::CanBroadcast) || flags.testFlag(QNetworkInterface::IsLoopBack))
            continue;
        const auto entries = iface.addressEntries();
        for (const QNetworkAddressEntry& entry : entries) {
            if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol)
                continue;
            const QHostAddress bc = entry.broadcast();
            if (!bc.isNull() && !result.contains(bc))
                result.append(bc);
        }
    }
    return result;
}

} // namespace nazar::sysinfo
