// Ustoz panelidagi bitta o'quvchi kompyuteri.
#pragma once

#include "common/framecodec.h"
#include "common/peerconnection.h"
#include "common/protocol.h"

#include <QElapsedTimer>
#include <QHostAddress>
#include <QImage>
#include <QObject>
#include <QPointer>
#include <QStringList>

namespace nazar {

class Computer : public QObject {
    Q_OBJECT
public:
    explicit Computer(const QString& id, QObject* parent = nullptr);

    QString displayName() const { return host.isEmpty() ? id : host; }
    bool    isOnline() const { return conn && conn->isEstablished(); }
    bool    isConnecting() const { return conn && !conn->isEstablished() && !conn->isClosed(); }

    // Identifikatsiya va ma'lumotlar
    QString      id;
    QString      host;
    QString      user;
    QString      os;
    QString      version;
    QStringList  macs;
    QHostAddress address;
    quint16      port = kAgentPort;

    // Holat
    bool handRaised = false;
    bool locked = false;
    bool inDemo = false;

    // Ekran
    QImage       frame;
    FrameDecoder decoder;
    bool         fullStream = false;

    // Ulanish
    QPointer<PeerConnection> conn;
    QElapsedTimer            lastAttempt;
    int                      failures = 0;
};

} // namespace nazar
