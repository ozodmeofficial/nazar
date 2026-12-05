#include "common/discovery.h"

#include "common/protocol.h"
#include "common/sysinfo.h"

namespace nazar {

namespace {
const QByteArray kMagic("NZRD");
constexpr char kTypeProbe    = 0x01;
constexpr char kTypeAnnounce = 0x02;
constexpr int  kHeaderLen    = 4 + 1 + 8;
constexpr int  kMaxDatagram  = 1400;

QByteArray header(char type, const QByteArray& classId)
{
    QByteArray b = kMagic;
    b.append(type);
    b.append(classId);
    return b;
}

bool parseHeader(const QByteArray& data, const QByteArray& classId, char& type)
{
    if (data.size() < kHeaderLen || !data.startsWith(kMagic))
        return false;
    if (data.mid(5, 8) != classId)
        return false;
    type = data.at(4);
    return true;
}
} // namespace

// ------------------------------------------------------------------ Responder (agent)

DiscoveryResponder::DiscoveryResponder(const QByteArray& classId, InfoProvider provider, QObject* parent)
    : QObject(parent), m_classId(classId), m_provider(std::move(provider))
{
    m_timer.setInterval(4000);
    connect(&m_timer, &QTimer::timeout, this, &DiscoveryResponder::announceNow);
    connect(&m_socket, &QUdpSocket::readyRead, this, &DiscoveryResponder::onReadyRead);
}

bool DiscoveryResponder::start()
{
    const bool ok = m_socket.bind(QHostAddress::AnyIPv4, kDiscoveryAgentPort,
                                  QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    m_timer.start();
    announceNow();
    return ok;
}

QByteArray DiscoveryResponder::buildAnnouncement() const
{
    QByteArray packet = header(kTypeAnnounce, m_classId);
    packet.append(encodeMap(m_provider ? m_provider() : QVariantMap()));
    return packet;
}

void DiscoveryResponder::announceNow()
{
    const QByteArray packet = buildAnnouncement();
    if (packet.size() > kMaxDatagram)
        return;
    const auto targets = sysinfo::broadcastAddresses();
    for (const QHostAddress& addr : targets)
        m_sender.writeDatagram(packet, addr, kDiscoveryMasterPort);
}

void DiscoveryResponder::onReadyRead()
{
    while (m_socket.hasPendingDatagrams()) {
        QByteArray data;
        data.resize(static_cast<qsizetype>(qMax<qint64>(0, m_socket.pendingDatagramSize())));
        QHostAddress sender;
        quint16 senderPort = 0;
        const qint64 n = m_socket.readDatagram(data.data(), data.size(), &sender, &senderPort);
        if (n <= 0)
            continue;
        data.resize(static_cast<qsizetype>(n));
        char type = 0;
        if (!parseHeader(data, m_classId, type) || type != kTypeProbe)
            continue;
        const QByteArray reply = buildAnnouncement();
        if (reply.size() <= kMaxDatagram)
            m_sender.writeDatagram(reply, sender, senderPort);
    }
}

// ------------------------------------------------------------------ Scanner (ustoz)

DiscoveryScanner::DiscoveryScanner(const QByteArray& classId, QObject* parent)
    : QObject(parent), m_classId(classId)
{
    m_timer.setInterval(10000);
    connect(&m_timer, &QTimer::timeout, this, &DiscoveryScanner::probe);
    connect(&m_socket, &QUdpSocket::readyRead, this, &DiscoveryScanner::onReadyRead);
}

bool DiscoveryScanner::start()
{
    const bool ok = m_socket.bind(QHostAddress::AnyIPv4, kDiscoveryMasterPort,
                                  QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint);
    m_timer.start();
    probe();
    return ok;
}

void DiscoveryScanner::probe()
{
    const QByteArray packet = header(kTypeProbe, m_classId);
    const auto targets = sysinfo::broadcastAddresses();
    for (const QHostAddress& addr : targets)
        m_socket.writeDatagram(packet, addr, kDiscoveryAgentPort);
}

void DiscoveryScanner::onReadyRead()
{
    while (m_socket.hasPendingDatagrams()) {
        QByteArray data;
        data.resize(static_cast<qsizetype>(qMax<qint64>(0, m_socket.pendingDatagramSize())));
        QHostAddress sender;
        quint16 senderPort = 0;
        const qint64 n = m_socket.readDatagram(data.data(), data.size(), &sender, &senderPort);
        if (n <= 0)
            continue;
        data.resize(static_cast<qsizetype>(n));
        char type = 0;
        if (!parseHeader(data, m_classId, type) || type != kTypeAnnounce)
            continue;

        const QVariantMap info = decodeMap(data.mid(kHeaderLen));
        Announcement a;
        a.id      = info.value(QStringLiteral("id")).toString();
        a.host    = info.value(QStringLiteral("host")).toString();
        a.user    = info.value(QStringLiteral("user")).toString();
        a.os      = info.value(QStringLiteral("os")).toString();
        a.version = info.value(QStringLiteral("ver")).toString();
        a.macs    = info.value(QStringLiteral("macs")).toStringList();
        a.port    = static_cast<quint16>(info.value(QStringLiteral("port")).toUInt());
        if (sender.protocol() == QAbstractSocket::IPv6Protocol) {
            bool ok = false;
            const quint32 v4 = sender.toIPv4Address(&ok);
            if (ok)
                sender = QHostAddress(v4);
        }
        a.address = sender;
        if (a.id.isEmpty() || a.port == 0)
            continue;
        emit announced(a);
    }
}

} // namespace nazar
