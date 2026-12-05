// Nazar integratsion testlari (Qt): kodek, shifrlangan ulanish va HAQIQIY agent jarayoni bilan
// uchdan-uchgacha (end-to-end) sinov. CI'da QT_QPA_PLATFORM=offscreen bilan ishga tushadi.
#include "common/bytesconv.h"
#include "common/framecodec.h"
#include "common/identity.h"
#include "common/peerconnection.h"
#include "common/protocol.h"
#include "core/classkey.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QPainter>
#include <QProcess>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QThread>
#include <QtEndian>
#include <QFile>

#include <cstdio>
#include <functional>

using namespace nazar;

static int g_failed = 0;
static int g_passed = 0;

#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (cond) {                                                                    \
            ++g_passed;                                                                \
        } else {                                                                       \
            ++g_failed;                                                                \
            std::printf("  XATO: %s:%d  %s\n", __FILE__, __LINE__, #cond);             \
            std::fflush(stdout);                                                       \
        }                                                                              \
    } while (0)

static bool waitFor(const std::function<bool()>& cond, int ms)
{
    QDeadlineTimer deadline(ms);
    while (!cond()) {
        if (deadline.hasExpired())
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    return true;
}

static double meanAbsDiff(const QImage& a, const QImage& b)
{
    if (a.size() != b.size())
        return 1e9;
    const QImage x = a.convertToFormat(QImage::Format_RGB32);
    const QImage y = b.convertToFormat(QImage::Format_RGB32);
    double sum = 0;
    for (int r = 0; r < x.height(); ++r) {
        const auto* p = reinterpret_cast<const QRgb*>(x.constScanLine(r));
        const auto* q = reinterpret_cast<const QRgb*>(y.constScanLine(r));
        for (int c = 0; c < x.width(); ++c)
            sum += qAbs(qRed(p[c]) - qRed(q[c])) + qAbs(qGreen(p[c]) - qGreen(q[c])) + qAbs(qBlue(p[c]) - qBlue(q[c]));
    }
    return sum / (3.0 * x.width() * x.height());
}

static QImage testImage(int w, int h)
{
    QImage img(w, h, QImage::Format_RGB32);
    QPainter p(&img);
    QLinearGradient g(0, 0, w, h);
    g.setColorAt(0, QColor(30, 60, 120));
    g.setColorAt(1, QColor(220, 230, 240));
    p.fillRect(img.rect(), g);
    p.setPen(Qt::black);
    for (int i = 0; i < 20; ++i)
        p.drawText(20, 30 + i * 24, QStringLiteral("Nazar test qatori %1 — Salom dunyo").arg(i));
    return img;
}

// ------------------------------------------------------------------ Kodek

static void testCodec()
{
    std::printf("[framecodec]\n");
    TileEncoder enc(80);
    FrameDecoder dec;

    const QImage a = testImage(1280, 720);
    const EncodedFrame k = enc.encode(a);
    CHECK(k.keyframe && k.rects == 1);
    CHECK(dec.decode(k.data));
    CHECK(meanAbsDiff(dec.image(), a) < 6.0);

    // O'zgarishsiz kadr — hech narsa yuborilmaydi
    CHECK(enc.encode(a).isEmpty());

    // Kichik o'zgarish — faqat bir nechta bo'lak
    QImage b = a.copy();
    {
        QPainter p(&b);
        p.fillRect(QRect(300, 200, 90, 40), Qt::red);
    }
    const EncodedFrame d = enc.encode(b);
    CHECK(!d.keyframe && d.rects >= 1 && d.rects <= 4);
    CHECK(d.data.size() < k.data.size() / 4);
    CHECK(dec.decode(d.data));
    CHECK(meanAbsDiff(dec.image(), b) < 6.0);
    std::printf("  keyframe=%lld bayt, delta=%lld bayt (%d to'rtburchak)\n",
                static_cast<long long>(k.data.size()), static_cast<long long>(d.data.size()), d.rects);

    // Asossiz delta — rad etiladi (keyframe so'rash kerak)
    FrameDecoder fresh;
    CHECK(!fresh.decode(d.data));

    // Buzilgan ma'lumot — xavfsiz rad etiladi
    QByteArray broken = d.data;
    broken.truncate(broken.size() / 2);
    FrameDecoder dec2;
    CHECK(dec2.decode(k.data));
    CHECK(!dec2.decode(broken));
    CHECK(!dec2.decode(QByteArray("garbage")));

    // O'lcham o'zgarsa — avtomatik keyframe
    const EncodedFrame s = enc.encode(testImage(640, 360));
    CHECK(s.keyframe);

    // Katta qismi o'zgarsa — keyframe
    const EncodedFrame big = enc.encode(testImage(640, 360).mirrored(true, true));
    CHECK(big.keyframe);
}

// ------------------------------------------------------------------ Ulanish

static void testConnection()
{
    std::printf("[peerconnection]\n");
    const core::KeyPair teacher = core::ed25519Generate();
    const core::KeyPair agent = core::ed25519Generate();
    const core::Bytes fp = core::classkey::fingerprint(teacher.pub);

    QTcpServer server;
    CHECK(server.listen(QHostAddress::LocalHost, 0));

    PeerConnection* responder = nullptr;
    QList<QPair<quint16, QByteArray>> atAgent, atTeacher;
    QObject::connect(&server, &QTcpServer::newConnection, [&] {
        responder = new PeerConnection(
            PeerConnection::Role::Responder, agent,
            [fp](const QByteArray& pub) { return core::classkey::matches(fp, fromQ(pub)); });
        QObject::connect(responder, &PeerConnection::messageReceived,
                         [&](quint16 t, const QByteArray& p) { atAgent.append({t, p}); });
        responder->attachSocket(server.nextPendingConnection());
    });

    const QString expectedAgentId = identity::idFromPublicKey(toQ(agent.pub));
    PeerConnection initiator(PeerConnection::Role::Initiator, teacher, [&](const QByteArray& pub) {
        return identity::idFromPublicKey(pub) == expectedAgentId;
    });
    QObject::connect(&initiator, &PeerConnection::messageReceived,
                     [&](quint16 t, const QByteArray& p) { atTeacher.append({t, p}); });
    initiator.connectToHost(QHostAddress::LocalHost, server.serverPort());

    CHECK(waitFor([&] { return initiator.isEstablished() && responder && responder->isEstablished(); }, 5000));
    CHECK(initiator.peerId() == expectedAgentId);

    // Kichik va katta xabarlar, ikki tomonga
    QByteArray big(5 * 1024 * 1024, Qt::Uninitialized);
    for (auto& ch : big)
        ch = static_cast<char>(QRandomGenerator::global()->generate());
    CHECK(initiator.sendMap(Msg::Lock, {{QStringLiteral("on"), true}, {QStringLiteral("text"), QStringLiteral("Salom")}}));
    CHECK(initiator.send(Msg::FileChunk, big));
    CHECK(waitFor([&] { return atAgent.size() >= 2; }, 10000));
    if (atAgent.size() >= 2) {
        CHECK(atAgent[0].first == static_cast<quint16>(Msg::Lock));
        CHECK(decodeMap(atAgent[0].second).value(QStringLiteral("text")).toString() == QStringLiteral("Salom"));
        CHECK(atAgent[1].second == big);
    }
    CHECK(responder->sendMap(Msg::HandRaise, {{QStringLiteral("raised"), true}}));
    CHECK(waitFor([&] { return atTeacher.size() >= 1; }, 5000));
    if (!atTeacher.isEmpty())
        CHECK(decodeMap(atTeacher[0].second).value(QStringLiteral("raised")).toBool());

    initiator.close();
    CHECK(waitFor([&] { return responder->isClosed(); }, 5000));
    delete responder;
    responder = nullptr;

    // Boshqa ustoz (kalit mos emas) — agent rad etishi kerak
    const core::KeyPair impostor = core::ed25519Generate();
    QString closeReason;
    PeerConnection bad(PeerConnection::Role::Initiator, impostor, nullptr);
    QObject::connect(&bad, &PeerConnection::closed, [&](const QString& r) { closeReason = r; });
    bad.connectToHost(QHostAddress::LocalHost, server.serverPort());
    CHECK(waitFor([&] { return responder && responder->isClosed(); }, 5000));
    CHECK(!(responder && responder->isEstablished()));
    CHECK(waitFor([&] { return bad.isClosed(); }, 5000));
    delete responder;
}

// ------------------------------------------------------------------ Haqiqiy agent (E2E)

static void testAgentEndToEnd()
{
#ifndef NAZAR_AGENT_PATH
    std::printf("[agent e2e] o'tkazib yuborildi\n");
#else
    std::printf("[agent e2e]\n");
    const core::KeyPair teacher = core::ed25519Generate();
    const QString classKey = QString::fromStdString(core::classkey::format(core::classkey::fingerprint(teacher.pub)));
    const quint16 port = static_cast<quint16>(47900 + QRandomGenerator::global()->bounded(500));

    QTemporaryDir home;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    env.insert(QStringLiteral("HOME"), home.path());
    env.insert(QStringLiteral("XDG_CONFIG_HOME"), home.path() + QStringLiteral("/.config"));
    env.insert(QStringLiteral("TMPDIR"), home.path());
    env.insert(QStringLiteral("TEMP"), home.path());
    env.insert(QStringLiteral("TMP"), home.path());

    QProcess agentProc;
    agentProc.setProcessEnvironment(env);
    agentProc.setProcessChannelMode(QProcess::ForwardedChannels);
    agentProc.start(QStringLiteral(NAZAR_AGENT_PATH),
                    {QStringLiteral("--key"), classKey, QStringLiteral("--port"), QString::number(port),
                     QStringLiteral("--autostart"), QStringLiteral("off")});
    CHECK(agentProc.waitForStarted(10000));

    QList<QPair<quint16, QByteArray>> received;
    auto count = [&](Msg type) {
        int n = 0;
        for (const auto& m : received)
            if (m.first == static_cast<quint16>(type))
                ++n;
        return n;
    };
    auto last = [&](Msg type) {
        for (auto it = received.crbegin(); it != received.crend(); ++it)
            if (it->first == static_cast<quint16>(type))
                return decodeMap(it->second);
        return QVariantMap();
    };

    PeerConnection* conn = nullptr;
    // Agent portni ochguncha bir necha marta urinamiz
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 15000) {
        conn = new PeerConnection(PeerConnection::Role::Initiator, teacher, nullptr);
        QObject::connect(conn, &PeerConnection::messageReceived,
                         [&](quint16 type, const QByteArray& p) { received.append({type, p}); });
        conn->connectToHost(QHostAddress::LocalHost, port);
        if (waitFor([&] { return conn->isEstablished() || conn->isClosed(); }, 3000) && conn->isEstablished())
            break;
        delete conn;
        conn = nullptr;
        waitFor([] { return false; }, 300);
    }
    CHECK(conn && conn->isEstablished());
    if (!conn) {
        agentProc.kill();
        agentProc.waitForFinished();
        return;
    }

    CHECK(waitFor([&] { return count(Msg::AgentInfo) > 0 && count(Msg::Status) > 0; }, 5000));
    const QVariantMap info = last(Msg::AgentInfo);
    CHECK(!info.value(QStringLiteral("id")).toString().isEmpty());
    CHECK(info.value(QStringLiteral("id")).toString() == conn->peerId());
    CHECK(info.value(QStringLiteral("port")).toInt() == port);
    std::printf("  agent: %s / %s / %s\n", qPrintable(info.value(QStringLiteral("host")).toString()),
                qPrintable(info.value(QStringLiteral("os")).toString()),
                qPrintable(info.value(QStringLiteral("macs")).toStringList().join(QLatin1Char(','))));

    // Ekran oqimi
    conn->sendMap(Msg::StreamStart, {{QStringLiteral("maxW"), 480}, {QStringLiteral("fps"), 10},
                                     {QStringLiteral("q"), 60}, {QStringLiteral("credits"), 1}});
    const bool gotFrame = waitFor([&] { return count(Msg::VideoFrame) > 0; }, 8000);
    CHECK(gotFrame);
    if (gotFrame) {
        FrameDecoder dec;
        QByteArray frame;
        for (const auto& m : std::as_const(received))
            if (m.first == static_cast<quint16>(Msg::VideoFrame)) {
                frame = m.second;
                break;
            }
        CHECK(dec.decode(frame));
        std::printf("  birinchi kadr: %dx%d, %lld bayt\n", dec.image().width(), dec.image().height(),
                    static_cast<long long>(frame.size()));
        CHECK(dec.image().width() <= 480);
        // Flow control: ack yubormaguncha ikkinchi kadr kelmasligi kerak
        waitFor([] { return false; }, 600);
        CHECK(count(Msg::VideoFrame) == 1);
        conn->send(Msg::FrameAck);
        conn->send(Msg::RequestKeyframe);
        CHECK(waitFor([&] { return count(Msg::VideoFrame) >= 2; }, 5000));
    }

    // Qulflash -> Status locked=true
    received.clear();
    conn->sendMap(Msg::Lock, {{QStringLiteral("on"), true}});
    CHECK(waitFor([&] { return last(Msg::Status).value(QStringLiteral("locked")).toBool(); }, 5000));
    conn->sendMap(Msg::Lock, {{QStringLiteral("on"), false}});
    CHECK(waitFor([&] { return count(Msg::Status) > 0 && !last(Msg::Status).value(QStringLiteral("locked")).toBool(); }, 5000));

    // Demo -> Status demo=true, kadr -> DemoAck
    received.clear();
    conn->sendMap(Msg::DemoStart, {{QStringLiteral("fullscreen"), false}});
    CHECK(waitFor([&] { return last(Msg::Status).value(QStringLiteral("demo")).toBool(); }, 5000));
    conn->send(Msg::DemoFrame, TileEncoder::encodeFull(testImage(640, 360), 70).data);
    CHECK(waitFor([&] { return count(Msg::DemoAck) > 0; }, 5000));
    CHECK(!last(Msg::DemoAck).value(QStringLiteral("needKey")).toBool());
    conn->send(Msg::DemoStop);
    CHECK(waitFor([&] { return count(Msg::Status) > 1 && !last(Msg::Status).value(QStringLiteral("demo")).toBool(); }, 5000));

    // Fayl yuborish
    received.clear();
    const QByteArray content = QByteArray("Salom, Nazar!\n").repeated(10000);
    const quint32 fileId = 42;
    conn->sendMap(Msg::FileBegin, {{QStringLiteral("id"), fileId}, {QStringLiteral("name"), QStringLiteral("../../evil test.txt")},
                                   {QStringLiteral("size"), static_cast<qint64>(content.size())}});
    QByteArray chunk(4, Qt::Uninitialized);
    qToBigEndian<quint32>(fileId, chunk.data());
    chunk.append(content);
    conn->send(Msg::FileChunk, chunk);
    conn->sendMap(Msg::FileEnd, {{QStringLiteral("id"), fileId}});
    CHECK(waitFor([&] { return count(Msg::FileResult) > 0; }, 5000));
    const QVariantMap fr = last(Msg::FileResult);
    CHECK(fr.value(QStringLiteral("ok")).toBool());
    const QString savedPath = fr.value(QStringLiteral("path")).toString();
    std::printf("  fayl saqlandi: %s\n", qPrintable(savedPath));
    CHECK(savedPath.endsWith(QStringLiteral("evil test.txt")));
    CHECK(!savedPath.contains(QStringLiteral("..")));
    QFile saved(savedPath);
    CHECK(saved.open(QIODevice::ReadOnly) && saved.readAll() == content);

    conn->close();
    delete conn;
    agentProc.kill();
    agentProc.waitForFinished(5000);
#endif
}

int main(int argc, char* argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    testCodec();
    testConnection();
    testAgentEndToEnd();
    std::printf("\nNatija: %d ta o'tdi, %d ta xato\n", g_passed, g_failed);
    return g_failed == 0 ? 0 : 1;
}
