#include "agent/inputinjector.h"

#include <QSet>
#include <Qt>

#include <windows.h>

namespace nazar {

namespace {

WORD qtKeyToVk(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return static_cast<WORD>('A' + (key - Qt::Key_A));
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return static_cast<WORD>('0' + (key - Qt::Key_0));
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
        return static_cast<WORD>(VK_F1 + (key - Qt::Key_F1));
    switch (key) {
    case Qt::Key_Return:
    case Qt::Key_Enter:     return VK_RETURN;
    case Qt::Key_Backspace: return VK_BACK;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:   return VK_TAB;
    case Qt::Key_Escape:    return VK_ESCAPE;
    case Qt::Key_Space:     return VK_SPACE;
    case Qt::Key_Delete:    return VK_DELETE;
    case Qt::Key_Insert:    return VK_INSERT;
    case Qt::Key_Home:      return VK_HOME;
    case Qt::Key_End:       return VK_END;
    case Qt::Key_PageUp:    return VK_PRIOR;
    case Qt::Key_PageDown:  return VK_NEXT;
    case Qt::Key_Left:      return VK_LEFT;
    case Qt::Key_Right:     return VK_RIGHT;
    case Qt::Key_Up:        return VK_UP;
    case Qt::Key_Down:      return VK_DOWN;
    case Qt::Key_Shift:     return VK_SHIFT;
    case Qt::Key_Control:   return VK_CONTROL;
    case Qt::Key_Alt:       return VK_MENU;
    case Qt::Key_Meta:      return VK_LWIN;
    case Qt::Key_CapsLock:  return VK_CAPITAL;
    case Qt::Key_NumLock:   return VK_NUMLOCK;
    case Qt::Key_Print:     return VK_SNAPSHOT;
    case Qt::Key_Pause:     return VK_PAUSE;
    case Qt::Key_Menu:      return VK_APPS;
    default:                return 0;
    }
}

bool isExtended(WORD vk)
{
    switch (vk) {
    case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
    case VK_PRIOR: case VK_NEXT: case VK_LEFT: case VK_RIGHT:
    case VK_UP: case VK_DOWN: case VK_LWIN: case VK_APPS: case VK_SNAPSHOT:
        return true;
    default:
        return false;
    }
}

void sendVk(WORD vk, bool down)
{
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = (down ? 0 : KEYEVENTF_KEYUP) | (isExtended(vk) ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &in, sizeof(INPUT));
}

void sendUnicode(const QString& text, bool down)
{
    for (const QChar ch : text) {
        INPUT in{};
        in.type = INPUT_KEYBOARD;
        in.ki.wVk = 0;
        in.ki.wScan = ch.unicode();
        in.ki.dwFlags = KEYEVENTF_UNICODE | (down ? 0 : KEYEVENTF_KEYUP);
        SendInput(1, &in, sizeof(INPUT));
    }
}

bool isModifier(int key)
{
    return key == Qt::Key_Shift || key == Qt::Key_Control || key == Qt::Key_Alt || key == Qt::Key_Meta;
}

} // namespace

struct InputInjector::Impl {
    QSet<int> pressedModifiers;
    QSet<int> pressedButtons;
};

InputInjector::InputInjector() : d(std::make_unique<Impl>()) {}

InputInjector::~InputInjector()
{
    releaseAll();
}

bool InputInjector::isSupported() const { return true; }

void InputInjector::mouseMove(const QPoint& pos)
{
    SetCursorPos(pos.x(), pos.y());
}

void InputInjector::mouseButton(int button, bool down)
{
    INPUT in{};
    in.type = INPUT_MOUSE;
    switch (button) {
    case 1: in.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP; break;
    case 2: in.mi.dwFlags = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP; break;
    case 4: in.mi.dwFlags = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP; break;
    default: return;
    }
    SendInput(1, &in, sizeof(INPUT));
    if (down)
        d->pressedButtons.insert(button);
    else
        d->pressedButtons.remove(button);
}

void InputInjector::wheel(int delta)
{
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_WHEEL;
    in.mi.mouseData = static_cast<DWORD>(delta);
    SendInput(1, &in, sizeof(INPUT));
}

void InputInjector::key(int qtKey, const QString& text, bool down)
{
    if (isModifier(qtKey)) {
        if (down)
            d->pressedModifiers.insert(qtKey);
        else
            d->pressedModifiers.remove(qtKey);
        sendVk(qtKeyToVk(qtKey), down);
        return;
    }
    const bool comboHeld = d->pressedModifiers.contains(Qt::Key_Control)
                           || d->pressedModifiers.contains(Qt::Key_Alt)
                           || d->pressedModifiers.contains(Qt::Key_Meta);
    // Oddiy harflarni Unicode sifatida yuboramiz — o'quvchida qaysi til
    // (lotin/kirill) tanlangan bo'lishidan qat'i nazar, aynan shu belgi chiqadi.
    if (!comboHeld && !text.isEmpty() && text.at(0).isPrint()) {
        sendUnicode(text, down);
        return;
    }
    const WORD vk = qtKeyToVk(qtKey);
    if (vk != 0)
        sendVk(vk, down);
}

void InputInjector::releaseAll()
{
    const auto mods = d->pressedModifiers;
    for (int key : mods)
        sendVk(qtKeyToVk(key), false);
    d->pressedModifiers.clear();
    const auto buttons = d->pressedButtons;
    for (int b : buttons)
        mouseButton(b, false);
    d->pressedButtons.clear();
}

} // namespace nazar
