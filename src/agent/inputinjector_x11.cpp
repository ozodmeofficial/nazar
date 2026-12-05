// Qt sarlavhalari X11 sarlavhalaridan OLDIN bo'lishi shart (X11 makrolari bilan to'qnashuv).
#include "agent/inputinjector.h"

#include <QSet>
#include <Qt>

#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>

namespace nazar {

namespace {

KeySym qtKeyToKeysym(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return XK_a + static_cast<KeySym>(key - Qt::Key_A);
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return XK_0 + static_cast<KeySym>(key - Qt::Key_0);
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
        return XK_F1 + static_cast<KeySym>(key - Qt::Key_F1);
    switch (key) {
    case Qt::Key_Return:    return XK_Return;
    case Qt::Key_Enter:     return XK_KP_Enter;
    case Qt::Key_Backspace: return XK_BackSpace;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:   return XK_Tab;
    case Qt::Key_Escape:    return XK_Escape;
    case Qt::Key_Space:     return XK_space;
    case Qt::Key_Delete:    return XK_Delete;
    case Qt::Key_Insert:    return XK_Insert;
    case Qt::Key_Home:      return XK_Home;
    case Qt::Key_End:       return XK_End;
    case Qt::Key_PageUp:    return XK_Page_Up;
    case Qt::Key_PageDown:  return XK_Page_Down;
    case Qt::Key_Left:      return XK_Left;
    case Qt::Key_Right:     return XK_Right;
    case Qt::Key_Up:        return XK_Up;
    case Qt::Key_Down:      return XK_Down;
    case Qt::Key_Shift:     return XK_Shift_L;
    case Qt::Key_Control:   return XK_Control_L;
    case Qt::Key_Alt:       return XK_Alt_L;
    case Qt::Key_Meta:      return XK_Super_L;
    case Qt::Key_CapsLock:  return XK_Caps_Lock;
    case Qt::Key_NumLock:   return XK_Num_Lock;
    case Qt::Key_Print:     return XK_Print;
    case Qt::Key_Pause:     return XK_Pause;
    case Qt::Key_Menu:      return XK_Menu;
    default:                return NoSymbol;
    }
}

KeySym charToKeysym(char32_t ucs)
{
    if (ucs < 0x100)
        return static_cast<KeySym>(ucs);
    return static_cast<KeySym>(0x01000000u | ucs);
}

bool isModifier(int key)
{
    return key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta;
}

} // namespace

struct InputInjector::Impl {
    Display*  display = nullptr;
    QSet<int> pressedModifiers;
    QSet<int> pressedButtons;

    void sendKeysym(KeySym sym, bool down)
    {
        if (!display || sym == NoSymbol)
            return;
        const KeyCode code = XKeysymToKeycode(display, sym);
        if (code == 0)
            return;
        XTestFakeKeyEvent(display, code, down ? True : False, CurrentTime);
        XFlush(display);
    }
};

InputInjector::InputInjector() : d(std::make_unique<Impl>())
{
    d->display = XOpenDisplay(nullptr);
}

InputInjector::~InputInjector()
{
    releaseAll();
    if (d->display)
        XCloseDisplay(d->display);
}

bool InputInjector::isSupported() const { return d->display != nullptr; }

void InputInjector::mouseMove(const QPoint& pos)
{
    if (!d->display)
        return;
    XTestFakeMotionEvent(d->display, -1, pos.x(), pos.y(), CurrentTime);
    XFlush(d->display);
}

void InputInjector::mouseButton(int button, bool down)
{
    if (!d->display)
        return;
    unsigned int xb = 0;
    switch (button) {
    case 1: xb = 1; break;
    case 2: xb = 3; break; // o'ng
    case 4: xb = 2; break; // o'rta
    default: return;
    }
    XTestFakeButtonEvent(d->display, xb, down ? True : False, CurrentTime);
    XFlush(d->display);
    if (down)
        d->pressedButtons.insert(button);
    else
        d->pressedButtons.remove(button);
}

void InputInjector::wheel(int delta)
{
    if (!d->display || delta == 0)
        return;
    const unsigned int xb = delta > 0 ? 4 : 5;
    int steps = qMax(1, qAbs(delta) / 120);
    while (steps-- > 0) {
        XTestFakeButtonEvent(d->display, xb, True, CurrentTime);
        XTestFakeButtonEvent(d->display, xb, False, CurrentTime);
    }
    XFlush(d->display);
}

void InputInjector::key(int qtKey, const QString& text, bool down)
{
    if (isModifier(qtKey)) {
        if (down)
            d->pressedModifiers.insert(qtKey);
        else
            d->pressedModifiers.remove(qtKey);
        d->sendKeysym(qtKeyToKeysym(qtKey), down);
        return;
    }
    const bool comboHeld = d->pressedModifiers.contains(Qt::Key_Control)
                           || d->pressedModifiers.contains(Qt::Key_Alt)
                           || d->pressedModifiers.contains(Qt::Key_Meta);
    if (!comboHeld && !text.isEmpty() && text.at(0).isPrint()) {
        const auto ucs = text.toUcs4();
        for (char32_t c : ucs)
            d->sendKeysym(charToKeysym(c), down);
        return;
    }
    d->sendKeysym(qtKeyToKeysym(qtKey), down);
}

void InputInjector::releaseAll()
{
    const auto mods = d->pressedModifiers;
    for (int key : mods)
        d->sendKeysym(qtKeyToKeysym(key), false);
    d->pressedModifiers.clear();
    const auto buttons = d->pressedButtons;
    for (int b : buttons)
        mouseButton(b, false);
    d->pressedButtons.clear();
}

} // namespace nazar
