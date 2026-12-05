// Nazar Agent — o'quvchi kompyuterida ishlaydigan asosiy obyekt.
#pragma once

#include "common/framecodec.h"
#include "core/crypto.h"

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSettings>
#include <QTcpServer>
#include <QTimer>
#include <QVariantMap>

namespace nazar {

class AgentSession;
class AgentTray;
class DemoViewer;
class DiscoveryResponder;
class InputInjector;
class LockScreen;

struct AgentOptions {
    QString classKey;      // --key
    bool    resetKey = false;
    int     autostart = -1; // -1 — o'zgartirmaslik, 0/1
    quint16 port = 0;
};

class AgentApp : public QObject {
    Q_OBJECT
public:
    explicit AgentApp(QObject* parent = nullptr);
    ~AgentApp() override;

    bool initialize(const AgentOptions& options);

    // AgentSession'lar uchun
    const core::KeyPair& identity() const { return m_identity; }
    QString     agentId() const { return m_agentId; }
    QVariantMap agentInfo() const;
    QVariantMap status() const;

    void setLocked(bool locked, const QString& text);
    void startDemo(AgentSession* owner, bool fullscreen);
    void stopDemo(AgentSession* owner);
    bool showDemoFrame(AgentSession* owner, const QByteArray& data);
    void showMessage(const QString& title, const QString& text);
    void handleInput(const QVariantMap& event);
    void notify(const QString& title, const QString& text);
    void broadcastStatus();

private:
    bool loadClassKey(const AgentOptions& options);
    void onNewConnection();
    void onSessionFinished(AgentSession* session);
    void onCaptureTick();
    void onHandRaiseToggled(bool raised);
    void onChatRequested();
    void releaseIfOrphaned();
    QPoint toPhysical(double nx, double ny) const;

    QSettings     m_settings;
    core::KeyPair m_identity;
    QString       m_agentId;
    QByteArray    m_classFingerprint;
    quint16       m_port = 0;

    QTcpServer          m_server;
    DiscoveryResponder* m_discovery = nullptr;
    QList<QPointer<AgentSession>> m_sessions;
    QTimer              m_captureTimer;

    LockScreen*    m_lock = nullptr;
    DemoViewer*    m_demo = nullptr;
    QPointer<AgentSession> m_demoOwner;
    FrameDecoder   m_demoDecoder;
    InputInjector* m_input = nullptr;
    AgentTray*     m_tray = nullptr;
    bool           m_handRaised = false;
    QString        m_lockText;
};

} // namespace nazar
