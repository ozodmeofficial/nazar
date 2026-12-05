#include "agent/demoviewer.h"

#include "agent/lockscreen.h"

#include <QCloseEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QScreen>

namespace nazar {

DemoViewer::DemoViewer(QWidget* parent) : QWidget(parent)
{
    setWindowTitle(tr("Ustoz ekrani — Nazar"));
    setAttribute(Qt::WA_OpaquePaintEvent);
    resize(1280, 720);
}

void DemoViewer::start(bool fullscreen)
{
    m_active = true;
    m_fullscreen = fullscreen;
    m_frame = QImage();
    if (fullscreen) {
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
        if (QScreen* screen = QGuiApplication::primaryScreen()) {
            setScreen(screen);
            setGeometry(screen->geometry());
        }
        showFullScreen();
        raise();
        activateWindow();
        grabKeyboard();
        LockScreen::setInputBlocked(true);
    } else {
        setWindowFlags(Qt::Window | Qt::WindowTitleHint | Qt::CustomizeWindowHint
                       | Qt::WindowMinMaxButtonsHint);
        showNormal();
        raise();
        activateWindow();
    }
    update();
}

void DemoViewer::stop()
{
    if (!m_active)
        return;
    m_active = false;
    if (m_fullscreen) {
        releaseKeyboard();
        LockScreen::setInputBlocked(false);
    }
    m_fullscreen = false;
    m_frame = QImage();
    hide();
}

void DemoViewer::setFrame(const QImage& frame)
{
    m_frame = frame;
    update();
}

void DemoViewer::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.fillRect(rect(), Qt::black);
    if (m_frame.isNull()) {
        p.setPen(Qt::white);
        p.drawText(rect(), Qt::AlignCenter, tr("Ustoz ekrani yuklanmoqda..."));
        return;
    }
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    const QSize scaled = m_frame.size().scaled(size(), Qt::KeepAspectRatio);
    const QRect target(QPoint((width() - scaled.width()) / 2, (height() - scaled.height()) / 2), scaled);
    p.drawImage(target, m_frame);
}

void DemoViewer::closeEvent(QCloseEvent* event)
{
    if (m_active)
        event->ignore(); // demo davomida o'quvchi yopa olmaydi
    else
        event->accept();
}

void DemoViewer::keyPressEvent(QKeyEvent* event)
{
    if (m_fullscreen)
        event->accept();
    else
        QWidget::keyPressEvent(event);
}

} // namespace nazar
