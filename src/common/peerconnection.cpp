#include "common/peerconnection.h"

#include "common/bytesconv.h"
#include "common/identity.h"

#include <QtEndian>

#include <cstring>

namespace nazar {

namespace {
constexpr int kHandshakeTimeoutMs = 10000;
constexpr int kKeepAliveMs        = 5000;
constexpr int kIdleTimeoutMs      = 20000;
} // namespace

PeerConnection::PeerConnection(Role role, const core::KeyPair& identity, Authorizer authorizer,
                               QObject* parent)
    : QObject(parent), m_role(role), m_identity(identity), m_authorizer(std::move(authorizer))
{
    m_handshake = std::make_unique<core::Handshake>(
        role == Role::Initiator ? core::Handshake::Role::Initiator : core::Handshake::Role::Responder,
        m_identity);

    m_handshakeTimer.setSingleShot(true);
    m_handshakeTimer.setInterval(kHandshakeTimeoutMs);
    connect(&m_handshakeTimer, &QTimer::timeout, this, [this] { close(tr("Handshake vaqti tugadi")); });

    m_keepAliveTimer.setInterval(kKeepAliveMs);
    connect(&m_keepAliveTimer, &QTimer::timeout, this, &PeerConnection::onKeepAliveTick);
}

PeerConnection::~PeerConnection()
{
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        delete m_socket;
        m_socket = nullptr;
    }
    core::secureWipe(m_identity.secret);
}

void PeerConnection::setupSocket()
{
    m_socket->setParent(this);
    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    m_socket->setSocketOption(QAbstractSocket::KeepAliveOption, 1);
    connect(m_socket, &QTcpSocket::connected, this, &PeerConnection::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &PeerConnection::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &PeerConnection::onDisconnected);
    connect(m_socket, &QTcpSocket::errorOccurred, this, &PeerConnection::onSocketError);
}

void PeerConnection::connectToHost(const QHostAddress& address, quint16 port)
{
    if (m_state != State::Idle || m_role != Role::Initiator)
        return;
    m_socket = new QTcpSocket(this);
    setupSocket();
    m_state = State::Connecting;
    m_handshakeTimer.start();
    m_socket->connectToHost(address, port);
}

void PeerConnection::attachSocket(QTcpSocket* socket)
{
    if (m_state != State::Idle || m_role != Role::Responder || !socket)
        return;
    m_socket = socket;
    setupSocket();
    m_state = State::Handshaking;
    m_handshakeTimer.start();
    m_lastReceive.start();
    if (m_socket->bytesAvailable() > 0)
        QMetaObject::invokeMethod(this, &PeerConnection::onReadyRead, Qt::QueuedConnection);
}

QString PeerConnection::peerId() const
{
    return m_peerPub.isEmpty() ? QString() : identity::idFromPublicKey(m_peerPub);
}

QHostAddress PeerConnection::peerAddress() const
{
    return m_socket ? m_socket->peerAddress() : QHostAddress();
}

qint64 PeerConnection::pendingBytes() const
{
    return m_socket ? m_socket->bytesToWrite() : 0;
}

void PeerConnection::onConnected()
{
    m_state = State::Handshaking;
    m_lastReceive.start();
    writeFrame(toQ(m_handshake->createM1()));
}

void PeerConnection::writeFrame(const QByteArray& frame)
{
    if (!m_socket || m_state == State::Closed)
        return;
    QByteArray header(4, Qt::Uninitialized);
    qToBigEndian<quint32>(static_cast<quint32>(frame.size()), header.data());
    m_socket->write(header);
    m_socket->write(frame);
}

bool PeerConnection::send(Msg type, const QByteArray& payload)
{
    if (m_state != State::Established)
        return false;
    core::Bytes plain(2 + static_cast<size_t>(payload.size()));
    const auto t = static_cast<quint16>(type);
    plain[0] = static_cast<uint8_t>(t >> 8);
    plain[1] = static_cast<uint8_t>(t & 0xff);
    if (!payload.isEmpty())
        std::memcpy(plain.data() + 2, payload.constData(), static_cast<size_t>(payload.size()));

    core::Bytes sealed;
    if (!m_channel.seal(plain.data(), plain.size(), sealed)) {
        close(tr("Shifrlash xatosi"));
        return false;
    }
    writeFrame(toQ(sealed));
    return true;
}

void PeerConnection::onReadyRead()
{
    if (!m_socket || m_state == State::Closed)
        return;
    m_buffer.append(m_socket->readAll());
    m_lastReceive.restart();

    qsizetype offset = 0;
    while (m_state != State::Closed && m_buffer.size() - offset >= 4) {
        const quint32 len = qFromBigEndian<quint32>(m_buffer.constData() + offset);
        if (len > static_cast<quint32>(kMaxFrameBytes)) {
            close(tr("Juda katta freym"));
            return;
        }
        if (m_buffer.size() - offset - 4 < static_cast<qsizetype>(len))
            break;
        const QByteArray frame = m_buffer.mid(offset + 4, static_cast<qsizetype>(len));
        offset += 4 + static_cast<qsizetype>(len);
        processFrame(frame);
    }
    if (m_state == State::Closed)
        return;
    if (offset > 0)
        m_buffer.remove(0, offset);
}

void PeerConnection::processFrame(const QByteArray& frame)
{
    if (m_state == State::Handshaking) {
        processHandshakeFrame(frame);
        return;
    }
    if (m_state != State::Established)
        return;

    core::Bytes plain;
    if (!m_channel.open(reinterpret_cast<const uint8_t*>(frame.constData()),
                        static_cast<size_t>(frame.size()), plain)
        || plain.size() < 2) {
        close(tr("Shifrlangan paket buzilgan"));
        return;
    }
    const quint16 type = static_cast<quint16>((plain[0] << 8) | plain[1]);
    const QByteArray payload(reinterpret_cast<const char*>(plain.data()) + 2,
                             static_cast<qsizetype>(plain.size() - 2));

    switch (static_cast<Msg>(type)) {
    case Msg::Ping:
        send(Msg::Pong);
        return;
    case Msg::Pong:
        return;
    default:
        emit messageReceived(type, payload);
    }
}

void PeerConnection::processHandshakeFrame(const QByteArray& frame)
{
    const core::Bytes msg = fromQ(frame);
    if (m_role == Role::Initiator) {
        auto m3 = m_handshake->processM2(msg);
        if (!m3) {
            close(tr("Handshake xatosi: %1").arg(QString::fromStdString(m_handshake->error())));
            return;
        }
        writeFrame(toQ(*m3));
        becomeEstablished();
        return;
    }

    // Responder
    if (!m_handshake->done() && m_handshake->peerStatic().empty()) {
        auto m2 = m_handshake->processM1(msg);
        if (!m2) {
            close(tr("Handshake xatosi: %1").arg(QString::fromStdString(m_handshake->error())));
            return;
        }
        writeFrame(toQ(*m2));
        return;
    }
    if (!m_handshake->processM3(msg)) {
        close(tr("Handshake xatosi: %1").arg(QString::fromStdString(m_handshake->error())));
        return;
    }
    becomeEstablished();
}

void PeerConnection::becomeEstablished()
{
    m_peerPub = toQ(m_handshake->peerStatic());
    if (m_authorizer && !m_authorizer(m_peerPub)) {
        close(tr("Ruxsat berilmagan (kalit mos emas)"));
        return;
    }
    m_channel = core::SecureChannel(m_handshake->txKey(), m_handshake->rxKey());
    m_handshake.reset();
    m_state = State::Established;
    m_handshakeTimer.stop();
    m_keepAliveTimer.start();
    m_lastReceive.restart();
    emit established();
}

void PeerConnection::onKeepAliveTick()
{
    if (m_state != State::Established)
        return;
    if (m_lastReceive.isValid() && m_lastReceive.elapsed() > kIdleTimeoutMs) {
        close(tr("Javob yo'q (timeout)"));
        return;
    }
    send(Msg::Ping);
}

void PeerConnection::onDisconnected()
{
    close(tr("Ulanish uzildi"));
}

void PeerConnection::onSocketError(QAbstractSocket::SocketError error)
{
    if (error == QAbstractSocket::RemoteHostClosedError)
        close(tr("Ulanish uzildi"));
    else
        close(m_socket ? m_socket->errorString() : tr("Tarmoq xatosi"));
}

void PeerConnection::close(const QString& reason)
{
    if (m_state == State::Closed)
        return;
    m_state = State::Closed;
    m_handshakeTimer.stop();
    m_keepAliveTimer.stop();
    m_buffer.clear();
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    emit closed(reason);
}

} // namespace nazar
