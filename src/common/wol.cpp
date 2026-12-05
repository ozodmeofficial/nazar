#include "common/wol.h"

#include "common/sysinfo.h"

#include <QUdpSocket>

namespace nazar::wol {

QByteArray magicPacket(const QString& mac)
{
    QString hex = mac;
    hex.remove(QLatin1Char(':')).remove(QLatin1Char('-')).remove(QLatin1Char('.'));
    if (hex.length() != 12)
        return {};
    const QByteArray raw = QByteArray::fromHex(hex.toLatin1());
    if (raw.size() != 6)
        return {};
    QByteArray packet(6, char(0xff));
    for (int i = 0; i < 16; ++i)
        packet.append(raw);
    return packet;
}

int wake(const QStringList& macs)
{
    QUdpSocket socket;
    const auto targets = sysinfo::broadcastAddresses();
    int sent = 0;
    for (const QString& mac : macs) {
        const QByteArray packet = magicPacket(mac);
        if (packet.isEmpty())
            continue;
        for (const QHostAddress& addr : targets) {
            for (quint16 port : {quint16(9), quint16(7)}) {
                if (socket.writeDatagram(packet, addr, port) == packet.size())
                    ++sent;
            }
        }
    }
    return sent;
}

} // namespace nazar::wol
