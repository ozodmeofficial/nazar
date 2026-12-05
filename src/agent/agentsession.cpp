#include "agent/agentsession.h"

#include "agent/agentapp.h"
#include "agent/platform.h"
#include "common/peerconnection.h"
#include "common/protocol.h"
#include "common/wol.h"

#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QStandardPaths>
#include <QtConcurrent/QtConcurrentRun>
#include <QtEndian>

namespace nazar {

namespace {
constexpr int    kAckTimeoutMs = 3000;
constexpr qint64 kMaxFileSize  = qint64(8) * 1024 * 1024 * 1024; // 8 GB

QString sanitizeFileName(const QString& name)
{
    QString base = QFileInfo(name).fileName();
    static const QString forbidden = QStringLiteral("\\/:*?\"<>|");
    for (QChar& ch : base) {
        if (forbidden.contains(ch) || ch.unicode() < 32)
            ch = QLatin1Char('_');
    }
    base = base.trimmed();
    while (base.startsWith(QLatin1Char('.')))
        base.remove(0, 1);
    if (base.isEmpty())
        base = QStringLiteral("fayl");
    return base;
}

QString uniquePath(const QString& dir, const QString& name)
{
    QString path = dir + QLatin1Char('/') + name;
    if (!QFile::exists(path) && !QFile::exists(path + QStringLiteral(".part")))
        return path;
    const QFileInfo fi(name);
    const QString stem = fi.completeBaseName();
    QString suffix;
    if (!fi.suffix().isEmpty())
        suffix = QStringLiteral(".") + fi.suffix();
    for (int i = 1; i < 10000; ++i) {
        path = QStringLiteral("%1/%2 (%3)%4").arg(dir, stem).arg(i).arg(suffix);
        if (!QFile::exists(path) && !QFile::exists(path + QStringLiteral(".part")))
            return path;
    }
    return dir + QLatin1Char('/') + name;
}
} // namespace

AgentSession::AgentSession(AgentApp* app, PeerConnection* connection, QObject* parent)
    : QObject(parent), m_app(app), m_conn(connection), m_encoder(std::make_shared<TileEncoder>(60))
{
    m_conn->setParent(this);
    connect(m_conn, &PeerConnection::established, this, [this] {
        m_conn->sendMap(Msg::AgentInfo, m_app->agentInfo());
        sendStatus();
        emit established(this);
    });
    connect(m_conn, &PeerConnection::messageReceived, this, &AgentSession::onMessage);
    connect(m_conn, &PeerConnection::closed, this, [this](const QString&) {
        abortAllFiles();
        emit finished(this);
    });
    m_sinceLastFrame.start();
    m_sinceLastAck.start();
}

AgentSession::~AgentSession()
{
    abortAllFiles();
}

bool AgentSession::isEstablished() const
{
    return m_conn && m_conn->isEstablished();
}

bool AgentSession::wantsFrame() const
{
    if (!m_streaming || m_encoding || !isEstablished())
        return false;
    if (m_conn->pendingBytes() > 4 * 1024 * 1024)
        return false; // tarmoq bo'g'ilgan — kutamiz
    if (m_inFlight >= m_credits) {
        // Javob (ack) kelmay qolsa — qayta tiklaymiz.
        if (m_sinceLastAck.elapsed() < kAckTimeoutMs)
            return false;
    }
    return m_sinceLastFrame.elapsed() >= 1000 / qMax(1, m_fps);
}

void AgentSession::submitCapture(const QImage& image)
{
    if (m_inFlight >= m_credits) {
        // Ack timeout: holatni tiklab, to'liq kadr yuboramiz.
        m_inFlight = 0;
        m_forceKeyframe = true;
    }
    m_encoding = true;
    m_sinceLastFrame.restart();

    const auto encoder = m_encoder;
    const int maxWidth = m_maxWidth;
    const bool force = m_forceKeyframe;
    m_forceKeyframe = false;

    auto* watcher = new QFutureWatcher<EncodedFrame>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        const EncodedFrame frame = watcher->result();
        watcher->deleteLater();
        m_encoding = false;
        if (frame.isEmpty() || !isEstablished())
            return;
        if (m_conn->send(Msg::VideoFrame, frame.data)) {
            if (m_inFlight == 0)
                m_sinceLastAck.restart();
            ++m_inFlight;
        }
    });
    watcher->setFuture(QtConcurrent::run([encoder, image, maxWidth, force]() -> EncodedFrame {
        const QImage scaled = (maxWidth > 0 && image.width() > maxWidth)
                                  ? image.scaledToWidth(maxWidth, Qt::SmoothTransformation)
                                  : image;
        return encoder->encode(scaled, force);
    }));
}

void AgentSession::sendStatus()
{
    if (isEstablished())
        m_conn->sendMap(Msg::Status, m_app->status());
}

void AgentSession::sendHandRaise(bool raised)
{
    if (isEstablished())
        m_conn->sendMap(Msg::HandRaise, {{QStringLiteral("raised"), raised}});
}

void AgentSession::sendChat(const QString& text)
{
    if (isEstablished())
        m_conn->sendMap(Msg::Chat, {{QStringLiteral("text"), text}});
}

void AgentSession::onMessage(quint16 type, const QByteArray& payload)
{
    switch (static_cast<Msg>(type)) {
    case Msg::StreamStart: {
        const QVariantMap m = decodeMap(payload);
        m_maxWidth = qBound(0, m.value(QStringLiteral("maxW"), 480).toInt(), 8192);
        m_fps      = qBound(1, m.value(QStringLiteral("fps"), 2).toInt(), 60);
        m_credits  = qBound(1, m.value(QStringLiteral("credits"), 1).toInt(), 4);
        m_encoder->setQuality(m.value(QStringLiteral("q"), 60).toInt());
        m_streaming = true;
        m_forceKeyframe = true;
        m_inFlight = 0;
        break;
    }
    case Msg::StreamStop:
        m_streaming = false;
        break;
    case Msg::FrameAck:
        if (m_inFlight > 0)
            --m_inFlight;
        m_sinceLastAck.restart();
        break;
    case Msg::RequestKeyframe:
        m_forceKeyframe = true;
        break;
    case Msg::Input:
        m_app->handleInput(decodeMap(payload));
        break;
    case Msg::Lock: {
        const QVariantMap m = decodeMap(payload);
        m_app->setLocked(m.value(QStringLiteral("on")).toBool(), m.value(QStringLiteral("text")).toString());
        break;
    }
    case Msg::Message: {
        const QVariantMap m = decodeMap(payload);
        m_app->showMessage(m.value(QStringLiteral("title"), tr("Ustozdan xabar")).toString(),
                           m.value(QStringLiteral("text")).toString());
        break;
    }
    case Msg::OpenUrl:
        platform::openUrl(decodeMap(payload).value(QStringLiteral("url")).toString());
        break;
    case Msg::RunProgram: {
        const QVariantMap m = decodeMap(payload);
        platform::runProgram(m.value(QStringLiteral("program")).toString(),
                             m.value(QStringLiteral("args")).toStringList());
        break;
    }
    case Msg::Power:
        platform::power(decodeMap(payload).value(QStringLiteral("action")).toString());
        break;
    case Msg::WakeRelay:
        wol::wake(decodeMap(payload).value(QStringLiteral("macs")).toStringList());
        break;
    case Msg::DemoStart:
        m_app->startDemo(this, decodeMap(payload).value(QStringLiteral("fullscreen")).toBool());
        break;
    case Msg::DemoStop:
        m_app->stopDemo(this);
        break;
    case Msg::DemoFrame: {
        const bool ok = m_app->showDemoFrame(this, payload);
        m_conn->sendMap(Msg::DemoAck, {{QStringLiteral("needKey"), !ok}});
        break;
    }
    case Msg::FileBegin:
        onFileBegin(decodeMap(payload));
        break;
    case Msg::FileChunk:
        onFileChunk(payload);
        break;
    case Msg::FileEnd:
        onFileEnd(decodeMap(payload));
        break;
    case Msg::Chat: {
        const QString text = decodeMap(payload).value(QStringLiteral("text")).toString();
        if (!text.isEmpty())
            m_app->showMessage(tr("Ustozdan xabar"), text);
        break;
    }
    default:
        break; // noma'lum turlar e'tiborsiz qoldiriladi (oldinga moslik)
    }
}

// ------------------------------------------------------------------ Fayllar

void AgentSession::onFileBegin(const QVariantMap& m)
{
    const quint32 id = m.value(QStringLiteral("id")).toUInt();
    const qint64 size = m.value(QStringLiteral("size")).toLongLong();
    const QString name = sanitizeFileName(m.value(QStringLiteral("name")).toString());

    auto fail = [&](const QString& error) {
        m_conn->sendMap(Msg::FileResult, {{QStringLiteral("id"), id},
                                          {QStringLiteral("ok"), false},
                                          {QStringLiteral("error"), error}});
    };
    if (size < 0 || size > kMaxFileSize || m_files.count(id)) {
        fail(tr("Noto'g'ri fayl so'rovi"));
        return;
    }
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    if (dir.isEmpty())
        dir = QDir::homePath();
    dir += QStringLiteral("/Nazar fayllar");
    if (!QDir().mkpath(dir)) {
        fail(tr("Papka yaratib bo'lmadi"));
        return;
    }

    IncomingFile in;
    in.name = name;
    in.size = size;
    in.finalPath = uniquePath(dir, name);
    in.file = std::make_unique<QFile>(in.finalPath + QStringLiteral(".part"));
    if (!in.file->open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        fail(tr("Faylni yozib bo'lmadi: %1").arg(in.file->errorString()));
        return;
    }
    m_files.emplace(id, std::move(in));
}

void AgentSession::onFileChunk(const QByteArray& payload)
{
    if (payload.size() < 4)
        return;
    const quint32 id = qFromBigEndian<quint32>(payload.constData());
    auto it = m_files.find(id);
    if (it == m_files.end())
        return;
    IncomingFile& in = it->second;
    const qint64 len = payload.size() - 4;
    if (in.received + len > in.size || in.file->write(payload.constData() + 4, len) != len) {
        in.file->remove();
        m_conn->sendMap(Msg::FileResult, {{QStringLiteral("id"), id},
                                          {QStringLiteral("ok"), false},
                                          {QStringLiteral("error"), tr("Yozishda xato")}});
        m_files.erase(it);
        return;
    }
    in.received += len;
}

void AgentSession::onFileEnd(const QVariantMap& m)
{
    const quint32 id = m.value(QStringLiteral("id")).toUInt();
    auto it = m_files.find(id);
    if (it == m_files.end())
        return;
    IncomingFile& in = it->second;
    in.file->close();
    bool ok = in.received == in.size;
    QString error;
    if (ok) {
        ok = QFile::rename(in.file->fileName(), in.finalPath);
        if (!ok)
            error = tr("Nomini o'zgartirib bo'lmadi");
    } else {
        error = tr("Fayl to'liq kelmadi");
    }
    if (!ok)
        in.file->remove();

    m_conn->sendMap(Msg::FileResult, {{QStringLiteral("id"), id},
                                      {QStringLiteral("ok"), ok},
                                      {QStringLiteral("path"), ok ? in.finalPath : QString()},
                                      {QStringLiteral("error"), error}});
    if (ok)
        m_app->notify(tr("Yangi fayl"), tr("Ustoz fayl yubordi: %1").arg(QFileInfo(in.finalPath).fileName()));
    m_files.erase(it);
}

void AgentSession::abortAllFiles()
{
    for (auto& [id, in] : m_files) {
        Q_UNUSED(id);
        if (in.file) {
            in.file->close();
            in.file->remove();
        }
    }
    m_files.clear();
}

} // namespace nazar
