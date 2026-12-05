// Ustoz tomoni: kompyuterlarni topish, ulanish, qayta ulanish va xabarlarni yo'naltirish.
#pragma once

#include "common/discovery.h"
#include "common/protocol.h"
#include "core/crypto.h"
#include "master/computer.h"

#include <QList>
#include <QObject>
#include <QSettings>
#include <QTimer>

namespace nazar {

class ComputerManager : public QObject {
    Q_OBJECT
public:
    ComputerManager(const core::KeyPair& teacher, const QByteArray& classFingerprint,
                    QObject* parent = nullptr);

    void start();

    const QList<Computer*>& computers() const { return m_computers; }
    Computer* find(const QString& id) const;
    QList<Computer*> onlineComputers() const;

    bool send(Computer* c, Msg type, const QByteArray& payload = {});
    bool sendMap(Computer* c, Msg type, const QVariantMap& map);
    int  sendToAll(const QList<Computer*>& targets, Msg type, const QVariantMap& map = {});

    void setFullStream(Computer* c, bool full);
    int  wake(const QList<Computer*>& targets);
    void removeComputer(Computer* c);

signals:
    void computerAdded(nazar::Computer* c);
    void computerRemoved(nazar::Computer* c);
    void computerChanged(nazar::Computer* c);
    void frameUpdated(nazar::Computer* c);
    void chatReceived(nazar::Computer* c, const QString& text);
    void handRaised(nazar::Computer* c, bool raised);
    void fileResult(nazar::Computer* c, const QVariantMap& result);
    void demoAck(nazar::Computer* c, bool needKey);
    void logMessage(const QString& text);

private:
    void onAnnouncement(const Announcement& a);
    void onReconnectTick();
    void connectTo(Computer* c);
    void onMessage(Computer* c, quint16 type, const QByteArray& payload);
    void sendStreamParams(Computer* c);
    Computer* addComputer(const QString& id);
    void load();
    void save();

    core::KeyPair     m_teacher;
    QByteArray        m_fingerprint;
    DiscoveryScanner* m_scanner = nullptr;
    QList<Computer*>  m_computers;
    QTimer            m_reconnectTimer;
    QTimer            m_saveTimer;
    QSettings         m_settings;
};

} // namespace nazar
