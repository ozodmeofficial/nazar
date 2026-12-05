#include "master/demobroadcaster.h"

#include "common/protocol.h"
#include "common/screengrabber.h"
#include "master/computer.h"
#include "master/computermanager.h"

#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>

namespace nazar {

namespace {
constexpr int kFrameIntervalMs = 66;   // ~15 kadr/s
constexpr int kMaxWidth        = 1920;
constexpr int kQuality         = 75;
constexpr int kMaxInFlight     = 2;
constexpr int kAckTimeoutMs    = 3000;
} // namespace

DemoBroadcaster::DemoBroadcaster(ComputerManager* manager, QObject* parent)
    : QObject(parent), m_manager(manager), m_encoder(std::make_shared<TileEncoder>(kQuality))
{
    m_timer.setInterval(kFrameIntervalMs);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &DemoBroadcaster::tick);
    connect(manager, &ComputerManager::demoAck, this, &DemoBroadcaster::onAck);
}

DemoBroadcaster::~DemoBroadcaster()
{
    stop();
}

void DemoBroadcaster::start(const QList<Computer*>& targets, bool fullscreen)
{
    if (m_active)
        stop();
    m_peers.clear();
    for (Computer* c : targets) {
        if (!c->isOnline())
            continue;
        Peer peer;
        peer.computer = c;
        peer.lastAck.start();
        m_peers.append(peer);
    }
    if (m_peers.isEmpty())
        return;
    m_encoder->reset();
    for (const Peer& p : std::as_const(m_peers))
        m_manager->sendMap(p.computer, Msg::DemoStart, {{QStringLiteral("fullscreen"), fullscreen}});
    m_active = true;
    m_timer.start();
    emit activeChanged(true);
}

void DemoBroadcaster::stop()
{
    if (!m_active)
        return;
    m_timer.stop();
    for (const Peer& p : std::as_const(m_peers))
        if (p.computer)
            m_manager->send(p.computer, Msg::DemoStop);
    m_peers.clear();
    m_active = false;
    emit activeChanged(false);
}

void DemoBroadcaster::tick()
{
    if (m_encoding)
        return;
    bool anyNeedKey = false;
    bool anyAlive = false;
    for (const Peer& p : std::as_const(m_peers)) {
        if (!p.computer || !p.computer->isOnline())
            continue;
        anyAlive = true;
        anyNeedKey = anyNeedKey || p.needKey;
    }
    if (!anyAlive)
        return;

    const CapturedScreen capture = grabPrimaryScreen();
    if (!capture.isValid())
        return;

    m_encoding = true;
    const auto encoder = m_encoder;
    const QImage image = capture.image;
    auto* watcher = new QFutureWatcher<Encoded>(this);
    connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher] {
        const Encoded encoded = watcher->result();
        watcher->deleteLater();
        m_encoding = false;
        if (m_active)
            deliver(encoded);
    });
    watcher->setFuture(QtConcurrent::run([encoder, image, anyNeedKey]() -> Encoded {
        const QImage scaled = image.width() > kMaxWidth
                                  ? image.scaledToWidth(kMaxWidth, Qt::SmoothTransformation)
                                  : image;
        Encoded out;
        out.delta = encoder->encode(scaled, false);
        if (anyNeedKey)
            out.key = out.delta.keyframe ? out.delta : TileEncoder::encodeFull(scaled, encoder->quality());
        return out;
    }));
}

void DemoBroadcaster::deliver(const Encoded& encoded)
{
    for (Peer& p : m_peers) {
        if (!p.computer || !p.computer->isOnline())
            continue;
        if (p.inFlight >= kMaxInFlight) {
            if (p.lastAck.elapsed() < kAckTimeoutMs) {
                // Sekin qabul qiluvchi: bu kadrni o'tkazib yuboramiz -> keyin to'liq kadr kerak.
                if (!encoded.delta.isEmpty())
                    p.needKey = true;
                continue;
            }
            p.inFlight = 0;
            p.needKey = true;
        }
        if (p.needKey) {
            if (encoded.key.isEmpty())
                continue; // keyingi tick'da to'liq kadr tayyorlanadi
            if (m_manager->send(p.computer, Msg::DemoFrame, encoded.key.data)) {
                p.needKey = false;
                if (p.inFlight == 0)
                    p.lastAck.restart();
                ++p.inFlight;
            }
            continue;
        }
        if (!encoded.delta.isEmpty() && m_manager->send(p.computer, Msg::DemoFrame, encoded.delta.data)) {
            if (p.inFlight == 0)
                p.lastAck.restart();
            ++p.inFlight;
        }
    }
}

void DemoBroadcaster::onAck(Computer* c, bool needKey)
{
    for (Peer& p : m_peers) {
        if (p.computer != c)
            continue;
        if (p.inFlight > 0)
            --p.inFlight;
        p.lastAck.restart();
        if (needKey)
            p.needKey = true;
        return;
    }
}

} // namespace nazar
