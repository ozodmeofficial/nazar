// Nazar — bitta shifrlangan TCP ulanish (to'liq asinxron, Qt event loop ustida).
//
// Freym formati: [u32 BE uzunlik][ma'lumot]. Dastlabki 3 freym — handshake (M1..M3),
// keyingilari SecureChannel bilan shifrlangan [u16 turi][payload].
//
// Diqqat: `closed` signalini qabul qilgan obyekt PeerConnection'ni faqat deleteLater()
// orqali o'chirishi kerak.
#pragma once

#include "common/protocol.h"
#include "core/handshake.h"
#include "core/securechannel.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>

#include <functional>
#include <memory>

namespace nazar {

class PeerConnection : public QObject {
    Q_OBJECT
public:
    enum class Role { Initiator, Responder };
    // Handshake tugagach, qarshi tomonning Ed25519 ochiq kaliti bilan chaqiriladi.
    using Authorizer = std::function<bool(const QByteArray& peerPublicKey)>;

    PeerConnection(Role role, const core::KeyPair& identity, Authorizer authorizer,
                   QObject* parent = nullptr);
    ~PeerConnection() override;

    void connectToHost(const QHostAddress& address, quint16 port);
    void attachSocket(QTcpSocket* socket); // egalikni oladi

    bool         isEstablished() const { return m_state == State::Established; }
    bool         isClosed() const { return m_state == State::Closed; }
    QByteArray   peerPublicKey() const { return m_peerPub; }
    QString      peerId() const;
    QHostAddress peerAddress() const;
    qint64       pendingBytes() const;

    bool send(Msg type, const QByteArray& payload = {});
    bool sendMap(Msg type, const QVariantMap& map) { return send(type, encodeMap(map)); }
    void close(const QString& reason = QString());

signals:
    void established();
    void messageReceived(quint16 type, const QByteArray& payload);
    void closed(const QString& reason);

private:
    enum class State { Idle, Connecting, Handshaking, Established, Closed };

    void setupSocket();
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void onSocketError(QAbstractSocket::SocketError error);
    void onKeepAliveTick();
    void processFrame(const QByteArray& frame);
    void processHandshakeFrame(const QByteArray& frame);
    void writeFrame(const QByteArray& frame);
    void becomeEstablished();

    Role          m_role;
    core::KeyPair m_identity;
    Authorizer    m_authorizer;

    QTcpSocket*   m_socket = nullptr;
    State         m_state = State::Idle;

    std::unique_ptr<core::Handshake> m_handshake;
    core::SecureChannel m_channel;

    QByteArray    m_buffer;
    QByteArray    m_peerPub;
    QTimer        m_handshakeTimer;
    QTimer        m_keepAliveTimer;
    QElapsedTimer m_lastReceive;
};

} // namespace nazar
