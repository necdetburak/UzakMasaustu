#include "InputInjector.h"
#include "Protocol.h"

#include <windows.h>

namespace {
void send(INPUT &in)
{
    SendInput(1, &in, sizeof(INPUT));
}
} // namespace

void InputInjector::mouseMove(quint16 nx, quint16 ny)
{
    if (m_target.isEmpty())
        return;
    // Target pixel on the shared monitor, in virtual-desktop coordinates.
    const double px = m_target.x() + (double(nx) / 65535.0) * (m_target.width() - 1);
    const double py = m_target.y() + (double(ny) / 65535.0) * (m_target.height() - 1);

    const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int vw = qMax(2, GetSystemMetrics(SM_CXVIRTUALSCREEN));
    const int vh = qMax(2, GetSystemMetrics(SM_CYVIRTUALSCREEN));

    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dx = LONG(((px - vx) * 65535.0) / (vw - 1) + 0.5);
    in.mi.dy = LONG(((py - vy) * 65535.0) / (vh - 1) + 0.5);
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    send(in);
}

void InputInjector::mouseButton(quint8 button, bool down)
{
    INPUT in{};
    in.type = INPUT_MOUSE;
    switch (button) {
    case proto::Left:
        in.mi.dwFlags = down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP;
        break;
    case proto::Right:
        in.mi.dwFlags = down ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_RIGHTUP;
        break;
    case proto::Middle:
        in.mi.dwFlags = down ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_MIDDLEUP;
        break;
    case proto::X1:
    case proto::X2:
        in.mi.dwFlags = down ? MOUSEEVENTF_XDOWN : MOUSEEVENTF_XUP;
        in.mi.mouseData = button == proto::X1 ? XBUTTON1 : XBUTTON2;
        break;
    default:
        return;
    }
    if (down)
        m_buttons.insert(button);
    else
        m_buttons.remove(button);
    send(in);
}

void InputInjector::wheel(qint16 dx, qint16 dy)
{
    // QWheelEvent::angleDelta uses 1/8 degree; 120 units == one notch == WHEEL_DELTA.
    if (dy) {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = MOUSEEVENTF_WHEEL;
        in.mi.mouseData = DWORD(qint32(dy));
        send(in);
    }
    if (dx) {
        INPUT in{};
        in.type = INPUT_MOUSE;
        in.mi.dwFlags = MOUSEEVENTF_HWHEEL;
        in.mi.mouseData = DWORD(qint32(-dx));
        send(in);
    }
}

void InputInjector::key(quint32 virtualKey, quint32 scanCode, bool down)
{
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    const quint32 scan = scanCode & 0xFF;
    const bool extended = (scanCode & 0x100) != 0;
    if (scan) {
        in.ki.wScan = WORD(scan);
        in.ki.dwFlags = KEYEVENTF_SCANCODE;
    } else if (virtualKey) {
        in.ki.wVk = WORD(virtualKey);
    } else {
        return;
    }
    if (extended)
        in.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
    if (!down)
        in.ki.dwFlags |= KEYEVENTF_KEYUP;

    const quint64 id = (quint64(virtualKey) << 32) | scanCode;
    if (down)
        m_keys.insert(id);
    else
        m_keys.remove(id);
    send(in);
}

void InputInjector::releaseAll()
{
    const auto keys = m_keys;
    for (quint64 id : keys)
        key(quint32(id >> 32), quint32(id & 0xFFFFFFFF), false);
    const auto buttons = m_buttons;
    for (quint8 b : buttons)
        mouseButton(b, false);
    m_keys.clear();
    m_buttons.clear();
}
