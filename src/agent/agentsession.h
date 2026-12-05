// Bitta ustoz ulanishi: ekran oqimi (flow control bilan), buyruqlar, fayl qabul qilish.
#pragma once

#include "common/framecodec.h"

#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QObject>

#include <map>
#include <memory>

namespace nazar {

class AgentApp;
class PeerConnection;

class AgentSession : public QObject {
    Q_OBJECT
public:
    AgentSession(AgentApp* app, PeerConnection* connection, QObject* parent = nullptr);
    ~AgentSession() override;

    PeerConnection* connection() const { return m_conn; }
    bool isEstablished() const;

    // Ekran oqimi: AgentApp har bir "tick"da so'raydi.
    bool wantsFrame() const;
    void submitCapture(const QImage& image);

    void sendStatus();
    void sendHandRaise(bool raised);
    void sendChat(const QString& text);

signals:
    void established(nazar::AgentSession* session);
    void finished(nazar::AgentSession* session);

private:
    void onMessage(quint16 type, const QByteArray& payload);
    void onFileBegin(const QVariantMap& m);
    void onFileChunk(const QByteArray& payload);
    void onFileEnd(const QVariantMap& m);
    void abortAllFiles();

    struct IncomingFile {
        QString                name;
        QString                finalPath;
        qint64                 size = 0;
        qint64                 received = 0;
        std::unique_ptr<QFile> file;
    };

    AgentApp*       m_app;
    PeerConnection* m_conn;

    // Oqim parametrlari
    bool          m_streaming = false;
    int           m_maxWidth = 480;
    int           m_fps = 2;
    int           m_credits = 1;
    int           m_inFlight = 0;
    bool          m_encoding = false;
    bool          m_forceKeyframe = true;
    QElapsedTimer m_sinceLastFrame;
    QElapsedTimer m_sinceLastAck;
    std::shared_ptr<TileEncoder> m_encoder;

    std::map<quint32, IncomingFile> m_files;
};

} // namespace nazar
