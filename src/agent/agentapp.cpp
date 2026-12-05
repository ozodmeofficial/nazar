#include "agent/agentapp.h"

#include "agent/agentsession.h"
#include "agent/demoviewer.h"
#include "agent/inputinjector.h"
#include "agent/lockscreen.h"
#include "agent/platform.h"
#include "agent/trayicon.h"
#include "common/bytesconv.h"
#include "common/discovery.h"
#include "common/identity.h"
#include "common/peerconnection.h"
#include "common/protocol.h"
#include "common/screengrabber.h"
#include "common/sysinfo.h"
#include "core/classkey.h"

#include <QGuiApplication>
#include <QInputDialog>
#include <QMessageBox>
#include <QScreen>
#include <QTcpSocket>

namespace nazar {

namespace {
const QString kSeedKey        = QStringLiteral("identity/seed");
const QString kFingerprintKey = QStringLiteral("class/fingerprint");
const QString kPortKey        = QStringLiteral("network/port");
const QString kAutostartKey   = QStringLiteral("general/autostartConfigured");
constexpr int kOrphanGraceMs  = 15000;
} // namespace

AgentApp::AgentApp(QObject* parent)
    : QObject(parent), m_settings(QStringLiteral("Nazar"), QStringLiteral("Agent"))
{
}

AgentApp::~AgentApp()
{
    if (m_lock)
        m_lock->hide();
    if (m_demo)
        m_demo->stop();
    delete m_demo;
    delete m_input;
}

bool AgentApp::loadClassKey(const AgentOptions& options)
{
    if (options.resetKey)
        m_settings.remove(kFingerprintKey);

    if (!options.classKey.isEmpty()) {
        const auto fp = core::classkey::parse(options.classKey.toStdString());
        if (!fp) {
            QMessageBox::critical(nullptr, tr("Nazar"), tr("Sinf kaliti noto'g'ri: %1").arg(options.classKey));
            return false;
        }
        m_settings.setValue(kFingerprintKey, toQ(*fp).toBase64());
        m_settings.sync();
    }

    m_classFingerprint = QByteArray::fromBase64(m_settings.value(kFingerprintKey).toByteArray());
    while (m_classFingerprint.size() != static_cast<int>(core::classkey::kFingerprintLen)) {
        bool ok = false;
        const QString text = QInputDialog::getText(
            nullptr, tr("Nazar — sinfga ulanish"),
            tr("Ustoz bergan sinf kalitini kiriting:\n(masalan: K7QF-92MD-XA3P-...)"),
            QLineEdit::Normal, QString(), &ok);
        if (!ok)
            return false;
        const auto fp = core::classkey::parse(text.toStdString());
        if (!fp) {
            QMessageBox::warning(nullptr, tr("Nazar"),
                                 tr("Kalit noto'g'ri yoki xato yozilgan. Qaytadan tekshirib kiriting."));
            continue;
        }
        m_classFingerprint = toQ(*fp);
        m_settings.setValue(kFingerprintKey, m_classFingerprint.toBase64());
        m_settings.sync();
    }
    return true;
}

bool AgentApp::initialize(const AgentOptions& options)
{
    m_identity = identity::loadOrCreate(m_settings, kSeedKey);
    m_agentId = identity::idFromPublicKey(toQ(m_identity.pub));

    if (!loadClassKey(options))
        return false;

    if (options.autostart >= 0) {
        platform::setAutostart(options.autostart == 1);
        m_settings.setValue(kAutostartKey, true);
    } else if (!m_settings.value(kAutostartKey).toBool()) {
        // Birinchi ishga tushirishda — avtomatik yoqamiz ("o'rnatdim va unutdim").
        platform::setAutostart(true);
        m_settings.setValue(kAutostartKey, true);
    }

    m_port = options.port ? options.port
                          : static_cast<quint16>(m_settings.value(kPortKey, static_cast<int>(kAgentPort)).toUInt());
    if (!m_server.listen(QHostAddress::Any, m_port)) {
        QMessageBox::critical(nullptr, tr("Nazar"),
                              tr("%1-portni ochib bo'lmadi: %2\nBalki agent allaqachon ishlayapti?")
                                  .arg(m_port)
                                  .arg(m_server.errorString()));
        return false;
    }
    connect(&m_server, &QTcpServer::newConnection, this, &AgentApp::onNewConnection);

    const QByteArray classId = toQ(core::classkey::classId(fromQ(m_classFingerprint)));
    m_discovery = new DiscoveryResponder(classId, [this] { return agentInfo(); }, this);
    m_discovery->start();

    m_lock = new LockScreen(this);
    m_demo = new DemoViewer();
    m_input = new InputInjector();

    m_tray = new AgentTray(this);
    connect(m_tray, &AgentTray::handRaiseToggled, this, &AgentApp::onHandRaiseToggled);
    connect(m_tray, &AgentTray::chatRequested, this, &AgentApp::onChatRequested);

    m_captureTimer.setInterval(30);
    m_captureTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_captureTimer, &QTimer::timeout, this, &AgentApp::onCaptureTick);
    m_captureTimer.start();
    return true;
}

QVariantMap AgentApp::agentInfo() const
{
    return {
        {QStringLiteral("id"), m_agentId},
        {QStringLiteral("host"), sysinfo::hostName()},
        {QStringLiteral("user"), sysinfo::userName()},
        {QStringLiteral("os"), sysinfo::osName()},
        {QStringLiteral("ver"), QStringLiteral(NAZAR_VERSION)},
        {QStringLiteral("port"), static_cast<int>(m_port)},
        {QStringLiteral("macs"), sysinfo::macAddresses()},
    };
}

QVariantMap AgentApp::status() const
{
    return {
        {QStringLiteral("locked"), m_lock && m_lock->isActive()},
        {QStringLiteral("demo"), m_demo && m_demo->isActive()},
        {QStringLiteral("hand"), m_handRaised},
    };
}

void AgentApp::onNewConnection()
{
    while (m_server.hasPendingConnections()) {
        QTcpSocket* socket = m_server.nextPendingConnection();
        const QByteArray fingerprint = m_classFingerprint;
        auto authorizer = [fingerprint](const QByteArray& teacherPub) {
            return core::classkey::matches(fromQ(fingerprint), fromQ(teacherPub));
        };
        auto* conn = new PeerConnection(PeerConnection::Role::Responder, m_identity, authorizer, this);
        auto* session = new AgentSession(this, conn, this);
        connect(session, &AgentSession::established, this, [this](AgentSession*) {
            int count = 0;
            for (const auto& s : std::as_const(m_sessions))
                if (s && s->isEstablished())
                    ++count;
            m_tray->setTeacherCount(count);
        });
        connect(session, &AgentSession::finished, this, &AgentApp::onSessionFinished);
        m_sessions.append(session);
        conn->attachSocket(socket);
    }
}

void AgentApp::onSessionFinished(AgentSession* session)
{
    m_sessions.removeAll(session);
    if (m_demoOwner == session)
        stopDemo(session);
    m_input->releaseAll();
    session->deleteLater();

    int count = 0;
    for (const auto& s : std::as_const(m_sessions))
        if (s && s->isEstablished())
            ++count;
    m_tray->setTeacherCount(count);

    // Ustoz dasturi to'satdan yopilsa, o'quvchi qulfda qolib ketmasligi uchun.
    QTimer::singleShot(kOrphanGraceMs, this, &AgentApp::releaseIfOrphaned);
}

void AgentApp::releaseIfOrphaned()
{
    for (const auto& s : std::as_const(m_sessions))
        if (s && s->isEstablished())
            return;
    if (m_lock->isActive())
        setLocked(false, QString());
    if (m_demo->isActive()) {
        m_demo->stop();
        m_demoOwner = nullptr;
    }
}

void AgentApp::onCaptureTick()
{
    QList<AgentSession*> due;
    for (const auto& s : std::as_const(m_sessions))
        if (s && s->wantsFrame())
            due.append(s);
    if (due.isEmpty())
        return;
    const CapturedScreen capture = grabPrimaryScreen();
    if (!capture.isValid())
        return;
    for (AgentSession* s : std::as_const(due))
        s->submitCapture(capture.image);
}

void AgentApp::setLocked(bool locked, const QString& text)
{
    m_lockText = text;
    if (locked) {
        m_input->releaseAll();
        m_lock->show(text);
    } else {
        m_lock->hide();
    }
    broadcastStatus();
}

void AgentApp::startDemo(AgentSession* owner, bool fullscreen)
{
    m_demoOwner = owner;
    m_demoDecoder.reset();
    m_demo->start(fullscreen);
    broadcastStatus();
}

void AgentApp::stopDemo(AgentSession* owner)
{
    if (m_demoOwner && m_demoOwner != owner)
        return;
    m_demoOwner = nullptr;
    m_demo->stop();
    m_demoDecoder.reset();
    broadcastStatus();
}

bool AgentApp::showDemoFrame(AgentSession* owner, const QByteArray& data)
{
    if (owner != m_demoOwner || !m_demo->isActive())
        return true; // eski kadr — e'tiborsiz, lekin keyframe so'ramaymiz
    if (!m_demoDecoder.decode(data))
        return false;
    m_demo->setFrame(m_demoDecoder.image());
    return true;
}

void AgentApp::showMessage(const QString& title, const QString& text)
{
    auto* box = new QMessageBox(QMessageBox::Information, title, text, QMessageBox::Ok);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setWindowFlags(box->windowFlags() | Qt::WindowStaysOnTopHint);
    box->setModal(false);
    box->show();
    box->raise();
    box->activateWindow();
}

void AgentApp::notify(const QString& title, const QString& text)
{
    if (m_tray)
        m_tray->notify(title, text);
}

QPoint AgentApp::toPhysical(double nx, double ny) const
{
    QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen)
        return {};
    const qreal dpr = screen->devicePixelRatio();
    const QRect g = screen->geometry();
    const int w = qRound(g.width() * dpr);
    const int h = qRound(g.height() * dpr);
    const int x = qRound(g.x() * dpr) + qRound(qBound(0.0, nx, 1.0) * (w - 1));
    const int y = qRound(g.y() * dpr) + qRound(qBound(0.0, ny, 1.0) * (h - 1));
    return {x, y};
}

void AgentApp::handleInput(const QVariantMap& e)
{
    if (!m_input || !m_input->isSupported() || m_lock->isActive())
        return;
    const QString t = e.value(QStringLiteral("t")).toString();
    const double x = e.value(QStringLiteral("x")).toDouble();
    const double y = e.value(QStringLiteral("y")).toDouble();

    if (t == QLatin1String(input::MouseMove)) {
        m_input->mouseMove(toPhysical(x, y));
    } else if (t == QLatin1String(input::MouseDown) || t == QLatin1String(input::MouseUp)) {
        m_input->mouseMove(toPhysical(x, y));
        m_input->mouseButton(e.value(QStringLiteral("b")).toInt(), t == QLatin1String(input::MouseDown));
    } else if (t == QLatin1String(input::Wheel)) {
        m_input->wheel(e.value(QStringLiteral("d")).toInt());
    } else if (t == QLatin1String(input::KeyDown) || t == QLatin1String(input::KeyUp)) {
        m_input->key(e.value(QStringLiteral("k")).toInt(), e.value(QStringLiteral("s")).toString(),
                     t == QLatin1String(input::KeyDown));
    }
}

void AgentApp::broadcastStatus()
{
    for (const auto& s : std::as_const(m_sessions))
        if (s)
            s->sendStatus();
}

void AgentApp::onHandRaiseToggled(bool raised)
{
    m_handRaised = raised;
    for (const auto& s : std::as_const(m_sessions))
        if (s)
            s->sendHandRaise(raised);
    broadcastStatus();
}

void AgentApp::onChatRequested()
{
    bool ok = false;
    const QString text = QInputDialog::getText(nullptr, tr("Ustozga xabar"), tr("Xabaringiz:"),
                                               QLineEdit::Normal, QString(), &ok);
    if (!ok || text.trimmed().isEmpty())
        return;
    for (const auto& s : std::as_const(m_sessions))
        if (s)
            s->sendChat(text.trimmed());
}

} // namespace nazar
