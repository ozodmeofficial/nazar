#pragma once

#include <QHostAddress>
#include <QList>
#include <QString>
#include <QStringList>

namespace nazar::sysinfo {

QString     hostName();
QString     userName();
QString     osName();
QStringList macAddresses();          // Wake-on-LAN uchun avtomatik yig'iladi
QList<QHostAddress> broadcastAddresses(); // barcha faol IPv4 interfeyslar + 255.255.255.255

} // namespace nazar::sysinfo
