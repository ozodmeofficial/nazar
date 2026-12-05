#include "master/remotewindow.h"

#include "common/protocol.h"
#include "master/computer.h"
#include "master/computermanager.h"

#include <QAction>
#include <QCloseEvent>
#include <QDateTime>
#include <QDir>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QStandardPaths>
#include <QToolBar>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace nazar {

namespace {
int buttonCode(Qt::MouseButton b)
{
    switch (b) {
    case Qt::LeftButton:   return 1;
    case Qt::RightButton:  return 2;
    case Qt::MiddleButton: return 4;
    default:               return 0;
    }
}
} // namespace

// ------------------------------------------------------------------ RemoteCanvas

RemoteCanvas::RemoteCanvas(ComputerManager* manager, Computer* computer, QWidget* parent)
    : QWidget(parent), m_manager(manager), m_computer(computer)
{
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(320, 180);

    m_moveTimer.setSingleShot(true);
    m_moveTimer.setInterval(15); // ~60 Hz dan oshmasin
    connect(&m_moveTimer, &QTimer::timeout, this, &RemoteCanvas::flushMove);

    connect(manager, &ComputerManager::frameUpdated, this, [this](Computer* c) {
        if (c == m_computer)
            update();
    });
    connect(manager, &ComputerManager::computerChanged, this, [this](Computer* c) {
        if (c == m_computer)
            update();
    });
}

void RemoteCanvas::setControlEnabled(bool enabled)
{
    m_control = enabled;
    setCursor(enabled ? Qt::CrossCursor : Qt::ArrowCursor);
    if (enabled)
        setFocus();
}

QRectF RemoteCanvas::targetRect() const
{
    if (!m_computer || m_computer->frame.isNull())
        return {};
    const QSizeF scaled = QSizeF(m_computer->frame.size()).scaled(QSizeF(size()), Qt::KeepAspectRatio);
    return QRectF((width() - scaled.width()) / 2.0, (height() - scaled.height()) / 2.0, scaled.width(),
                  scaled.height());
}

bool RemoteCanvas::normalize(const QPointF& pos, double& nx, double& ny) const
{
    const QRectF t = targetRect();
    if (t.isEmpty())
        return false;
    nx = qBound(0.0, (pos.x() - t.left()) / t.width(), 1.0);
    ny = qBound(0.0, (pos.y() - t.top()) / t.height(), 1.0);
    return true;
}

void RemoteCanvas::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(15, 18, 25));
    if (!m_computer)
        return;
    if (m_computer->frame.isNull()) {
        p.setPen(Qt::white);
        p.drawText(rect(), Qt::AlignCenter, tr("Ekran kutilmoqda..."));
        return;
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(targetRect(), m_computer->frame);
    if (!m_computer->isOnline()) {
        p.fillRect(rect(), QColor(0, 0, 0, 150));
        p.setPen(Qt::white);
        p.drawText(rect(), Qt::AlignCenter, tr("Kompyuter oflayn"));
    }
}

void RemoteCanvas::sendInput(const QVariantMap& event)
{
    if (m_control && m_computer)
        m_manager->sendMap(m_computer, Msg::Input, event);
}

void RemoteCanvas::flushMove()
{
    if (!m_pendingMove)
        return;
    m_pendingMove = false;
    sendInput({{QStringLiteral("t"), QString::fromLatin1(input::MouseMove)},
               {QStringLiteral("x"), m_moveX},
               {QStringLiteral("y"), m_moveY}});
}

void RemoteCanvas::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_control)
        return;
    double nx = 0, ny = 0;
    if (!normalize(event->position(), nx, ny))
        return;
    m_moveX = nx;
    m_moveY = ny;
    m_pendingMove = true;
    if (!m_moveTimer.isActive())
        m_moveTimer.start();
}

void RemoteCanvas::mousePressEvent(QMouseEvent* event)
{
    if (!m_control)
        return;
    double nx = 0, ny = 0;
    const int b = buttonCode(event->button());
    if (!b || !normalize(event->position(), nx, ny))
        return;
    flushMove();
    sendInput({{QStringLiteral("t"), QString::fromLatin1(input::MouseDown)},
               {QStringLiteral("x"), nx}, {QStringLiteral("y"), ny}, {QStringLiteral("b"), b}});
}

void RemoteCanvas::mouseReleaseEvent(QMouseEvent* event)
{
    if (!m_control)
        return;
    double nx = 0, ny = 0;
    const int b = buttonCode(event->button());
    if (!b || !normalize(event->position(), nx, ny))
        return;
    flushMove();
    sendInput({{QStringLiteral("t"), QString::fromLatin1(input::MouseUp)},
               {QStringLiteral("x"), nx}, {QStringLiteral("y"), ny}, {QStringLiteral("b"), b}});
}

void RemoteCanvas::wheelEvent(QWheelEvent* event)
{
    if (!m_control)
        return;
    const int delta = event->angleDelta().y();
    if (delta != 0)
        sendInput({{QStringLiteral("t"), QString::fromLatin1(input::Wheel)}, {QStringLiteral("d"), delta}});
    event->accept();
}

void RemoteCanvas::keyPressEvent(QKeyEvent* event)
{
    if (!m_control) {
        QWidget::keyPressEvent(event);
        return;
    }
    if (!m_pressedKeys.contains(event->key()))
        m_pressedKeys.append(event->key());
    sendInput({{QStringLiteral("t"), QString::fromLatin1(input::KeyDown)},
               {QStringLiteral("k"), event->key()},
               {QStringLiteral("s"), event->text()}});
    event->accept();
}

void RemoteCanvas::keyReleaseEvent(QKeyEvent* event)
{
    if (!m_control) {
        QWidget::keyReleaseEvent(event);
        return;
    }
    if (event->isAutoRepeat()) {
        event->accept();
        return;
    }
    m_pressedKeys.removeAll(event->key());
    sendInput({{QStringLiteral("t"), QString::fromLatin1(input::KeyUp)},
               {QStringLiteral("k"), event->key()},
               {QStringLiteral("s"), event->text()}});
    event->accept();
}

bool RemoteCanvas::event(QEvent* event)
{
    // Tab/Shift+Tab fokusni almashtirmasin — o'quvchi kompyuteriga yuborilsin.
    if (m_control && event->type() == QEvent::KeyPress) {
        auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Tab || ke->key() == Qt::Key_Backtab) {
            keyPressEvent(ke);
            return true;
        }
    }
    return QWidget::event(event);
}

void RemoteCanvas::focusOutEvent(QFocusEvent* event)
{
    // Fokus yo'qolganda bosilgan tugmalar "yopishib" qolmasligi uchun.
    const auto keys = m_pressedKeys;
    for (int key : keys)
        sendInput({{QStringLiteral("t"), QString::fromLatin1(input::KeyUp)},
                   {QStringLiteral("k"), key}, {QStringLiteral("s"), QString()}});
    m_pressedKeys.clear();
    QWidget::focusOutEvent(event);
}

// ------------------------------------------------------------------ RemoteWindow

RemoteWindow::RemoteWindow(ComputerManager* manager, Computer* computer, bool control, QWidget* parent)
    : QWidget(parent, Qt::Window), m_manager(manager), m_computer(computer)
{
    setAttribute(Qt::WA_DeleteOnClose);
    resize(1280, 800);

    auto* toolbar = new QToolBar(this);
    toolbar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_canvas = new RemoteCanvas(manager, computer, this);

    m_controlAction = toolbar->addAction(tr("🖱 Boshqarish"));
    m_controlAction->setCheckable(true);
    m_controlAction->setToolTip(tr("Yoqilsa — sichqoncha va klaviatura o'quvchi kompyuteriga yuboriladi"));
    connect(m_controlAction, &QAction::toggled, m_canvas, &RemoteCanvas::setControlEnabled);

    auto* shot = toolbar->addAction(tr("📷 Skrinshot"));
    connect(shot, &QAction::triggered, this, &RemoteWindow::saveScreenshot);

    auto* full = toolbar->addAction(tr("⛶ To'liq ekran"));
    full->setCheckable(true);
    connect(full, &QAction::toggled, this, [this](bool on) {
        if (on)
            showFullScreen();
        else
            showNormal();
    });

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(toolbar);
    layout->addWidget(m_canvas, 1);

    connect(manager, &ComputerManager::computerChanged, this, [this](Computer* c) {
        if (c == m_computer)
            updateTitle();
    });
    connect(manager, &ComputerManager::computerRemoved, this, [this](Computer* c) {
        if (c == m_computer)
            close();
    });

    m_controlAction->setChecked(control);
    updateTitle();
    manager->setFullStream(computer, true);
}

RemoteWindow::~RemoteWindow()
{
    if (m_computer)
        m_manager->setFullStream(m_computer, false);
}

void RemoteWindow::closeEvent(QCloseEvent* event)
{
    if (m_computer)
        m_manager->setFullStream(m_computer, false);
    event->accept();
}

void RemoteWindow::updateTitle()
{
    if (!m_computer)
        return;
    QString title = m_computer->displayName();
    if (!m_computer->user.isEmpty())
        title += QStringLiteral(" — ") + m_computer->user;
    if (!m_computer->isOnline())
        title += tr(" (oflayn)");
    setWindowTitle(title + QStringLiteral(" · Nazar"));
}

void RemoteWindow::saveScreenshot()
{
    if (!m_computer || m_computer->frame.isNull())
        return;
    QString dir = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (dir.isEmpty())
        dir = QDir::homePath();
    dir += QStringLiteral("/Nazar");
    QDir().mkpath(dir);
    const QString path = QStringLiteral("%1/%2_%3.png")
                             .arg(dir, m_computer->displayName(),
                                  QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss")));
    if (m_computer->frame.save(path))
        QMessageBox::information(this, tr("Skrinshot"), tr("Saqlandi:\n%1").arg(path));
}

} // namespace nazar
