#include "agent/lockscreen.h"

#include <QCloseEvent>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QScreen>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace nazar {

// ------------------------------------------------------------------ Windows hook'lari

#ifdef Q_OS_WIN
namespace {
HHOOK g_keyboardHook = nullptr;
HHOOK g_mouseHook = nullptr;

LRESULT CALLBACK keyboardProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION) {
        const auto* info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
        if (!(info->flags & LLKHF_INJECTED))
            return 1; // foydalanuvchi bosgan tugma — yutib yuboramiz
    }
    return CallNextHookEx(g_keyboardHook, code, wParam, lParam);
}

LRESULT CALLBACK mouseProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION) {
        const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        if (!(info->flags & LLMHF_INJECTED))
            return 1;
    }
    return CallNextHookEx(g_mouseHook, code, wParam, lParam);
}
} // namespace
#endif

void LockScreen::setInputBlocked(bool blocked)
{
    // Qulflash va to'liq ekranli demo bir vaqtda ishlashi mumkin — hisoblagich bilan.
    static int s_refCount = 0;
    s_refCount = qMax(0, s_refCount + (blocked ? 1 : -1));
    blocked = s_refCount > 0;
#ifdef Q_OS_WIN
    if (blocked) {
        const HINSTANCE module = GetModuleHandleW(nullptr);
        if (!g_keyboardHook)
            g_keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardProc, module, 0);
        if (!g_mouseHook)
            g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, mouseProc, module, 0);
    } else {
        if (g_keyboardHook) {
            UnhookWindowsHookEx(g_keyboardHook);
            g_keyboardHook = nullptr;
        }
        if (g_mouseHook) {
            UnhookWindowsHookEx(g_mouseHook);
            g_mouseHook = nullptr;
        }
    }
#else
    Q_UNUSED(blocked);
#endif
}

// ------------------------------------------------------------------ LockWindow

LockWindow::LockWindow(const QString& text, QWidget* parent)
    : QWidget(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool), m_text(text)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setCursor(Qt::BlankCursor);
    setFocusPolicy(Qt::StrongFocus);
}

void LockWindow::setText(const QString& text)
{
    m_text = text;
    update();
}

void LockWindow::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QLinearGradient g(rect().topLeft(), rect().bottomRight());
    g.setColorAt(0.0, QColor(16, 24, 40));
    g.setColorAt(1.0, QColor(30, 41, 79));
    p.fillRect(rect(), g);

    const int base = qMax(24, height() / 14);
    QFont big = font();
    big.setPixelSize(base * 2);
    p.setFont(big);
    p.setPen(Qt::white);
    QRect iconRect(0, height() / 2 - base * 4, width(), base * 3);
    p.drawText(iconRect, Qt::AlignCenter, QStringLiteral("🔒"));

    QFont title = font();
    title.setPixelSize(base);
    title.setBold(true);
    p.setFont(title);
    QRect titleRect(0, height() / 2 - base, width(), base * 2);
    p.drawText(titleRect, Qt::AlignCenter, tr("Diqqat! Ustozga qarang"));

    if (!m_text.isEmpty()) {
        QFont sub = font();
        sub.setPixelSize(qMax(16, base / 2));
        p.setFont(sub);
        p.setPen(QColor(203, 213, 225));
        QRect textRect(width() / 8, height() / 2 + base, width() * 3 / 4, base * 4);
        p.drawText(textRect, Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap, m_text);
    }
}

void LockWindow::closeEvent(QCloseEvent* event)
{
    if (m_allowClose)
        event->accept();
    else
        event->ignore();
}

void LockWindow::keyPressEvent(QKeyEvent* event)
{
    event->accept(); // hech narsa qilmaymiz
}

// ------------------------------------------------------------------ LockScreen

LockScreen::LockScreen(QObject* parent) : QObject(parent)
{
    m_raiseTimer.setInterval(1000);
    connect(&m_raiseTimer, &QTimer::timeout, this, &LockScreen::keepOnTop);
}

LockScreen::~LockScreen()
{
    hide();
}

void LockScreen::show(const QString& text)
{
    if (isActive()) {
        for (const auto& w : std::as_const(m_windows))
            if (w)
                w->setText(text);
        return;
    }
    const auto screens = QGuiApplication::screens();
    for (QScreen* screen : screens) {
        auto* w = new LockWindow(text);
        w->setScreen(screen);
        w->setGeometry(screen->geometry());
        w->showFullScreen();
        w->raise();
        m_windows.append(w);
    }
    if (!m_windows.isEmpty() && m_windows.first()) {
        m_windows.first()->activateWindow();
        m_windows.first()->grabKeyboard();
        m_windows.first()->grabMouse();
    }
    setInputBlocked(true);
    m_raiseTimer.start();
}

void LockScreen::hide()
{
    m_raiseTimer.stop();
    setInputBlocked(false);
    for (const auto& w : std::as_const(m_windows)) {
        if (!w)
            continue;
        w->releaseKeyboard();
        w->releaseMouse();
        w->allowClose();
        w->close();
    }
    m_windows.clear();
}

void LockScreen::keepOnTop()
{
    for (const auto& w : std::as_const(m_windows)) {
        if (w)
            w->raise();
    }
    if (!m_windows.isEmpty() && m_windows.first())
        m_windows.first()->activateWindow();
}

} // namespace nazar
