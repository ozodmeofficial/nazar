#include "master/computermanager.h"

#include "common/bytesconv.h"
#include "common/identity.h"
#include "common/wol.h"
#include "core/classkey.h"

#include <algorithm>

namespace nazar {

namespace {
constexpr int kReconnectBaseMs = 2000;
constexpr int kReconnectMaxMs  = 30000;

QVariantMap thumbnailParams() { return {{QStringLiteral("maxW"), 480}, {QStringLiteral("fps"), 2},
                                        {QStringLiteral("q"), 55}, {QStringLiteral("credits"), 1}}; }
QVariantMap fullParams()      { return {{QStringLiteral("maxW"), 0}, {QStringLiteral("fps"), 25},
                                        {QStringLiteral("q"), 80}, {QStringLiteral("credits"), 2}}; }
} // namespace

ComputerManager::ComputerManager(const core::KeyPair& teacher, const QByteArray& classFingerprint,
                                 QObject* parent)
    : QObject(parent), m_teacher(teacher), m_fingerprint(classFingerprint),
      m_settings(QStringLiteral("Nazar"), QStringLiteral("Master"))
{
    m_reconnectTimer.setInterval(3000);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &ComputerManager::onReconnectTick);
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(2000);
    connect(&m_saveTimer, &QTimer::timeout, this, &ComputerManager::save);
}

void ComputerManager::start()
{
    load();
    const QByteArray classId = toQ(core::classkey::classId(fromQ(m_fingerprint)));
    m_scanner = new DiscoveryScanner(classId, this);
    connect(m_scanner, &DiscoveryScanner::announced, this, &ComputerManager::onAnnouncement);
    if (!m_scanner->start())
        emit logMessage(tr("⚠ UDP %1-portni ochib bo'lmadi — avtomatik topish cheklangan bo'lishi mumkin")
                            .arg(kDiscoveryMasterPort));
    m_reconnectTimer.start();
}

Computer* ComputerManager::find(const QString& id) const
{
    for (Computer* c : m_computers)
        if (c->id == id)
            return c;
    return nullptr;
}

QList<Computer*> ComputerManager::onlineComputers() const
{
    QList<Computer*> result;
    for (Computer* c : m_computers)
        if (c->isOnline())
            result.append(c);
    return result;
}

Computer* ComputerManager::addComputer(const QString& id)
{
    auto* c = new Computer(id, this);
    m_computers.append(c);
    emit computerAdded(c);
    return c;
}

void ComputerManager::removeComputer(Computer* c)
{
    if (!c || !m_computers.contains(c))
        return;
    m_computers.removeAll(c);
    emit computerRemoved(c);
    if (c->conn)
        c->conn->close();
    c->deleteLater();
    save();
}

void ComputerManager::onAnnouncement(const Announcement& a)
{
    Computer* c = find(a.id);
    bool changed = false;
    if (!c) {
        c = addComputer(a.id);
        emit logMessage(tr("🆕 Yangi kompyuter topildi: %1").arg(a.host));
        changed = true;
    }
    if (c->address != a.address || c->port != a.port) {
        c->address = a.address;
        c->port = a.port;
        changed = true;
    }
    if (c->host != a.host && !a.host.isEmpty()) { c->host = a.host; changed = true; }
    if (c->user != a.user) { c->user = a.user; changed = true; }
    if (!a.macs.isEmpty() && c->macs != a.macs) { c->macs = a.macs; changed = true; }
    if (changed) {
        emit computerChanged(c);
        m_saveTimer.start();
    }
    if (!c->isOnline() && !c->isConnecting())
        connectTo(c);
}

void ComputerManager::onReconnectTick()
{
    for (Computer* c : std::as_const(m_computers)) {
        if (c->isOnline() || c->isConnecting() || c->address.isNull())
            continue;
        const int backoff = qMin(kReconnectMaxMs, kReconnectBaseMs * (1 << qMin(c->failures, 4)));
        if (c->lastAttempt.isValid() && c->lastAttempt.elapsed() < backoff)
            continue;
        connectTo(c);
    }
}

void ComputerManager::connectTo(Computer* c)
{
    if (c->address.isNull() || c->isConnecting() || c->isOnline())
        return;
    c->lastAttempt.restart();

    const QString expectedId = c->id;
    auto authorizer = [expectedId](const QByteArray& agentPub) {
        // Agent identifikatori uning ochiq kalitidan hosil qilinadi — soxtalashtirib bo'lmaydi.
        return identity::idFromPublicKey(agentPub) == expectedId;
    };
    auto* conn = new PeerConnection(PeerConnection::Role::Initiator, m_teacher, authorizer, c);
    c->conn = conn;

    connect(conn, &PeerConnection::established, c, [this, c] {
        c->failures = 0;
        c->decoder.reset();
        sendStreamParams(c);
        emit computerChanged(c);
    });
    connect(conn, &PeerConnection::messageReceived, c, [this, c](quint16 type, const QByteArray& payload) {
        onMessage(c, type, payload);
    });
    connect(conn, &PeerConnection::closed, c, [this, c, conn](const QString& reason) {
        if (c->conn == conn)
            c->conn = nullptr;
        conn->deleteLater();
        ++c->failures;
        c->handRaised = false;
        c->inDemo = false;
        if (c->failures == 1)
            emit logMessage(tr("⚪ %1 uzildi: %2").arg(c->displayName(), reason));
        emit computerChanged(c);
    });
    emit computerChanged(c);
    conn->connectToHost(c->address, c->port);
}

void ComputerManager::sendStreamParams(Computer* c)
{
    sendMap(c, Msg::StreamStart, c->fullStream ? fullParams() : thumbnailParams());
}

void ComputerManager::setFullStream(Computer* c, bool full)
{
    if (!c || c->fullStream == full)
        return;
    c->fullStream = full;
    if (c->isOnline())
        sendStreamParams(c);
}

bool ComputerManager::send(Computer* c, Msg type, const QByteArray& payload)
{
    return c && c->isOnline() && c->conn->send(type, payload);
}

bool ComputerManager::sendMap(Computer* c, Msg type, const QVariantMap& map)
{
    return send(c, type, encodeMap(map));
}

int ComputerManager::sendToAll(const QList<Computer*>& targets, Msg type, const QVariantMap& map)
{
    const QByteArray payload = encodeMap(map);
    int count = 0;
    for (Computer* c : targets)
        if (send(c, type, payload))
            ++count;
    return count;
}

int ComputerManager::wake(const QList<Computer*>& targets)
{
    QStringList macs;
    for (Computer* c : targets)
        if (!c->isOnline())
            for (const QString& mac : std::as_const(c->macs))
                if (!macs.contains(mac))
                    macs.append(mac);
    if (macs.isEmpty())
        return 0;
    wol::wake(macs);
    // Boshqa subnetlardagi kompyuterlar uchun — yoniq agentlar orqali ham yuboramiz.
    sendToAll(onlineComputers(), Msg::WakeRelay, {{QStringLiteral("macs"), macs}});
    return static_cast<int>(macs.size());
}

void ComputerManager::onMessage(Computer* c, quint16 type, const QByteArray& payload)
{
    switch (static_cast<Msg>(type)) {
    case Msg::VideoFrame:
        if (c->decoder.decode(payload)) {
            c->frame = c->decoder.image();
            emit frameUpdated(c);
        } else {
            send(c, Msg::RequestKeyframe);
        }
        send(c, Msg::FrameAck);
        break;
    case Msg::AgentInfo: {
        const QVariantMap m = decodeMap(payload);
        c->host    = m.value(QStringLiteral("host"), c->host).toString();
        c->user    = m.value(QStringLiteral("user")).toString();
        c->os      = m.value(QStringLiteral("os")).toString();
        c->version = m.value(QStringLiteral("ver")).toString();
        const QStringList macs = m.value(QStringLiteral("macs")).toStringList();
        if (!macs.isEmpty())
            c->macs = macs;
        emit logMessage(tr("🟢 %1 ulandi (%2)").arg(c->displayName(), c->user));
        emit computerChanged(c);
        m_saveTimer.start();
        break;
    }
    case Msg::Status: {
        const QVariantMap m = decodeMap(payload);
        c->locked     = m.value(QStringLiteral("locked")).toBool();
        c->inDemo     = m.value(QStringLiteral("demo")).toBool();
        c->handRaised = m.value(QStringLiteral("hand")).toBool();
        emit computerChanged(c);
        break;
    }
    case Msg::HandRaise: {
        const bool raised = decodeMap(payload).value(QStringLiteral("raised")).toBool();
        c->handRaised = raised;
        emit handRaised(c, raised);
        emit computerChanged(c);
        break;
    }
    case Msg::Chat: {
        const QString text = decodeMap(payload).value(QStringLiteral("text")).toString();
        if (!text.isEmpty())
            emit chatReceived(c, text);
        break;
    }
    case Msg::FileResult:
        emit fileResult(c, decodeMap(payload));
        break;
    case Msg::DemoAck:
        emit demoAck(c, decodeMap(payload).value(QStringLiteral("needKey")).toBool());
        break;
    default:
        break;
    }
}

void ComputerManager::load()
{
    const int n = m_settings.beginReadArray(QStringLiteral("computers"));
    for (int i = 0; i < n; ++i) {
        m_settings.setArrayIndex(i);
        const QString id = m_settings.value(QStringLiteral("id")).toString();
        if (id.isEmpty() || find(id))
            continue;
        Computer* c = addComputer(id);
        c->host    = m_settings.value(QStringLiteral("host")).toString();
        c->user    = m_settings.value(QStringLiteral("user")).toString();
        c->os      = m_settings.value(QStringLiteral("os")).toString();
        c->macs    = m_settings.value(QStringLiteral("macs")).toStringList();
        c->address = QHostAddress(m_settings.value(QStringLiteral("address")).toString());
        c->port    = static_cast<quint16>(m_settings.value(QStringLiteral("port"), static_cast<int>(kAgentPort)).toUInt());
        emit computerChanged(c);
    }
    m_settings.endArray();
}

void ComputerManager::save()
{
    QList<Computer*> sorted = m_computers;
    std::sort(sorted.begin(), sorted.end(), [](Computer* a, Computer* b) {
        return a->displayName().compare(b->displayName(), Qt::CaseInsensitive) < 0;
    });
    m_settings.beginWriteArray(QStringLiteral("computers"), static_cast<int>(sorted.size()));
    for (int i = 0; i < sorted.size(); ++i) {
        const Computer* c = sorted.at(i);
        m_settings.setArrayIndex(i);
        m_settings.setValue(QStringLiteral("id"), c->id);
        m_settings.setValue(QStringLiteral("host"), c->host);
        m_settings.setValue(QStringLiteral("user"), c->user);
        m_settings.setValue(QStringLiteral("os"), c->os);
        m_settings.setValue(QStringLiteral("macs"), c->macs);
        m_settings.setValue(QStringLiteral("address"), c->address.toString());
        m_settings.setValue(QStringLiteral("port"), static_cast<int>(c->port));
    }
    m_settings.endArray();
    m_settings.sync();
}

} // namespace nazar
