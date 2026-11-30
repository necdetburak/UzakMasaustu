#pragma once

#include <QRect>
#include <QSet>

// Applies remote mouse/keyboard input on this machine via SendInput.
class InputInjector
{
public:
    // Rectangle of the shared monitor in virtual-desktop pixels.
    void setTargetRect(const QRect &rect) { m_target = rect; }

    void mouseMove(quint16 nx, quint16 ny);
    void mouseButton(quint8 button, bool down);
    void wheel(qint16 dx, qint16 dy);
    void key(quint32 virtualKey, quint32 scanCode, bool down);

    // Releases everything still held down (call on disconnect).
    void releaseAll();

private:
    QRect m_target;
    QSet<quint8> m_buttons;
    QSet<quint64> m_keys; // (vk << 32) | scan
};
