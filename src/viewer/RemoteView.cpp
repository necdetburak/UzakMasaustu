#include "RemoteView.h"
#include "Protocol.h"
#include "ViewerSession.h"

#include <QQuickWindow>
#include <QSGImageNode>

#include <windows.h>

RemoteView::RemoteView(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setFlag(ItemIsFocusScope, false);
    setActiveFocusOnTab(true);
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setCursor(Qt::ArrowCursor);
}

void RemoteView::setSession(ViewerSession *session)
{
    if (session == m_session)
        return;
    if (m_session)
        m_session->disconnect(this);
    m_session = session;
    if (m_session) {
        connect(m_session, &ViewerSession::frameReady, this, [this](const QImage &img) {
            m_frame = img;
            m_newFrame = true;
            update();
        });
        connect(m_session, &ViewerSession::stateChanged, this, [this] {
            updateKeyboardHook();
            if (m_session->state() != ViewerSession::Connected) {
                m_heldButtons.clear();
                m_heldKeys.clear();
                m_frame = QImage();
                m_newFrame = true;
                update();
            }
        });
    }
    emit sessionChanged();
}

void RemoteView::setControlEnabled(bool on)
{
    if (on == m_control)
        return;
    if (!on)
        releaseAll();
    m_control = on;
    emit controlEnabledChanged();
    updateKeyboardHook();
}

void RemoteView::setSmoothScaling(bool on)
{
    if (on == m_smooth)
        return;
    m_smooth = on;
    update();
    emit smoothScalingChanged();
}

QRectF RemoteView::imageRect() const
{
    if (m_frame.isNull() || width() <= 0 || height() <= 0)
        return {};
    const QSizeF img = m_frame.size();
    const qreal scale = qMin(width() / img.width(), height() / img.height());
    const QSizeF s = img * scale;
    return QRectF((width() - s.width()) / 2, (height() - s.height()) / 2, s.width(), s.height());
}

QSGNode *RemoteView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGImageNode *>(old);
    if (m_frame.isNull()) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = window()->createImageNode();
        node->setOwnsTexture(true);
        m_newFrame = true;
    }
    if (m_newFrame) {
        node->setTexture(window()->createTextureFromImage(m_frame));
        m_newFrame = false;
    }
    node->setFiltering(m_smooth ? QSGTexture::Linear : QSGTexture::Nearest);
    node->setRect(imageRect());
    return node;
}

bool RemoteView::sendPosition(const QPointF &pos)
{
    const QRectF r = imageRect();
    if (!m_session || r.isEmpty())
        return false;
    const qreal fx = qBound<qreal>(0.0, (pos.x() - r.x()) / r.width(), 1.0);
    const qreal fy = qBound<qreal>(0.0, (pos.y() - r.y()) / r.height(), 1.0);
    const QPoint p(qRound(fx * 65535.0), qRound(fy * 65535.0));
    if (p != m_lastSent) {
        m_lastSent = p;
        m_session->sendMouseMove(quint16(p.x()), quint16(p.y()));
    }
    return true;
}

quint8 RemoteView::buttonId(Qt::MouseButton b)
{
    switch (b) {
    case Qt::LeftButton: return proto::Left;
    case Qt::RightButton: return proto::Right;
    case Qt::MiddleButton: return proto::Middle;
    case Qt::BackButton: return proto::X1;
    case Qt::ForwardButton: return proto::X2;
    default: return 0;
    }
}

void RemoteView::mousePressEvent(QMouseEvent *e)
{
    forceActiveFocus(Qt::MouseFocusReason);
    e->accept();
    if (!m_control || !sendPosition(e->position()))
        return;
    if (const quint8 id = buttonId(e->button())) {
        m_heldButtons.insert(id);
        m_session->sendMouseButton(id, true);
    }
}

void RemoteView::mouseReleaseEvent(QMouseEvent *e)
{
    e->accept();
    if (!m_control || !m_session)
        return;
    sendPosition(e->position());
    if (const quint8 id = buttonId(e->button()); id && m_heldButtons.remove(id))
        m_session->sendMouseButton(id, false);
}

void RemoteView::mouseDoubleClickEvent(QMouseEvent *e)
{
    // Windows synthesizes double clicks from two press/release pairs itself.
    mousePressEvent(e);
}

void RemoteView::mouseMoveEvent(QMouseEvent *e)
{
    e->accept();
    if (m_control)
        sendPosition(e->position());
}

void RemoteView::hoverMoveEvent(QHoverEvent *e)
{
    e->accept();
    if (m_control)
        sendPosition(e->position());
}

void RemoteView::wheelEvent(QWheelEvent *e)
{
    e->accept();
    if (!m_control || !m_session)
        return;
    sendPosition(e->position());
    const QPoint d = e->angleDelta();
    if (!d.isNull())
        m_session->sendWheel(qint16(qBound(-32768, d.x(), 32767)), qint16(qBound(-32768, d.y(), 32767)));
}

void RemoteView::keyPressEvent(QKeyEvent *e)
{
    e->accept();
    if (!m_control || !m_session)
        return;
    const quint32 vk = e->nativeVirtualKey();
    const quint32 scan = e->nativeScanCode();
    if (!vk && !scan)
        return;
    m_heldKeys.insert((quint64(vk) << 32) | scan);
    m_session->sendKey(vk, scan, true);
}

void RemoteView::keyReleaseEvent(QKeyEvent *e)
{
    e->accept();
    if (e->isAutoRepeat() || !m_session)
        return;
    const quint32 vk = e->nativeVirtualKey();
    const quint32 scan = e->nativeScanCode();
    if (m_heldKeys.remove((quint64(vk) << 32) | scan))
        m_session->sendKey(vk, scan, false);
}

void RemoteView::focusOutEvent(QFocusEvent *e)
{
    releaseAll();
    updateKeyboardHook();
    QQuickItem::focusOutEvent(e);
}

void RemoteView::releaseAll()
{
    if (m_session) {
        for (quint64 k : std::as_const(m_heldKeys))
            m_session->sendKey(quint32(k >> 32), quint32(k & 0xFFFFFFFF), false);
        for (quint8 b : std::as_const(m_heldButtons))
            m_session->sendMouseButton(b, false);
    }
    m_heldKeys.clear();
    m_heldButtons.clear();
}

// ---------------------------------------------------------------------------
// Low-level keyboard hook
// ---------------------------------------------------------------------------

namespace {
HHOOK s_keyboardHook = nullptr;
RemoteView *s_hookOwner = nullptr;
} // namespace

void RemoteView::focusInEvent(QFocusEvent *e)
{
    QQuickItem::focusInEvent(e);
    updateKeyboardHook();
}

void RemoteView::itemChange(ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);
    if (change == ItemSceneChange) {
        disconnect(m_windowActiveConnection);
        if (value.window)
            m_windowActiveConnection =
                connect(value.window, &QWindow::activeChanged, this, &RemoteView::updateKeyboardHook);
        updateKeyboardHook();
    } else if (change == ItemActiveFocusHasChanged || change == ItemVisibleHasChanged) {
        updateKeyboardHook();
    }
}

void RemoteView::updateKeyboardHook()
{
    const bool want = m_control && m_session && m_session->state() == ViewerSession::Connected && isVisible()
        && hasActiveFocus() && window() && window()->isActive();
    installKeyboardHook(want);
}

void RemoteView::installKeyboardHook(bool on)
{
    if (on) {
        s_hookOwner = this;
        if (!s_keyboardHook)
            s_keyboardHook = SetWindowsHookExW(WH_KEYBOARD_LL, reinterpret_cast<HOOKPROC>(&RemoteView::keyboardHookProc),
                                               GetModuleHandleW(nullptr), 0);
    } else if (s_hookOwner == this) {
        s_hookOwner = nullptr;
        if (s_keyboardHook) {
            UnhookWindowsHookEx(s_keyboardHook);
            s_keyboardHook = nullptr;
        }
    }
}

bool RemoteView::handleHookKey(quint32 virtualKey, quint32 scanCode, bool down)
{
    if (!m_session || !m_control || !window())
        return false;
    // Only while our window really is in the foreground.
    if (GetForegroundWindow() != reinterpret_cast<HWND>(window()->winId()))
        return false;
    const quint64 id = (quint64(virtualKey) << 32) | scanCode;
    if (down) {
        m_heldKeys.insert(id);
        m_session->sendKey(virtualKey, scanCode, true);
    } else if (m_heldKeys.remove(id)) {
        m_session->sendKey(virtualKey, scanCode, false);
    } else {
        // Key went down before the hook was installed; still forward the release.
        m_session->sendKey(virtualKey, scanCode, false);
    }
    return true; // swallow locally
}

long long __stdcall RemoteView::keyboardHookProc(int code, unsigned long long wParam, long long lParam)
{
    if (code == HC_ACTION && s_hookOwner) {
        const auto *k = reinterpret_cast<const KBDLLHOOKSTRUCT *>(lParam);
        // Never re-forward input we (or another tool) injected.
        if (!(k->flags & LLKHF_INJECTED)) {
            const bool down = wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN;
            const quint32 scan = (k->scanCode & 0xFF) | ((k->flags & LLKHF_EXTENDED) ? 0x100 : 0);
            if (s_hookOwner->handleHookKey(k->vkCode, scan, down))
                return 1;
        }
    }
    return CallNextHookEx(s_keyboardHook, code, WPARAM(wParam), LPARAM(lParam));
}

RemoteView::~RemoteView()
{
    installKeyboardHook(false);
}
