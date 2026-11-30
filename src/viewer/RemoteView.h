#pragma once

#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QSet>

#include "ViewerSession.h"

// Displays the remote screen (letterboxed) and forwards mouse/keyboard input.
class RemoteView : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ViewerSession *session READ session WRITE setSession NOTIFY sessionChanged)
    Q_PROPERTY(bool controlEnabled READ controlEnabled WRITE setControlEnabled NOTIFY controlEnabledChanged)
    Q_PROPERTY(bool smooth READ smoothScaling WRITE setSmoothScaling NOTIFY smoothScalingChanged)
public:
    explicit RemoteView(QQuickItem *parent = nullptr);
    ~RemoteView() override;

    ViewerSession *session() const { return m_session; }
    void setSession(ViewerSession *session);
    bool controlEnabled() const { return m_control; }
    void setControlEnabled(bool on);
    bool smoothScaling() const { return m_smooth; }
    void setSmoothScaling(bool on);

    // Releases keys/buttons held locally (e.g. before the view goes away).
    Q_INVOKABLE void releaseAll();

signals:
    void sessionChanged();
    void controlEnabledChanged();
    void smoothScalingChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void hoverMoveEvent(QHoverEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void keyReleaseEvent(QKeyEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    QRectF imageRect() const;
    bool sendPosition(const QPointF &pos);
    static quint8 buttonId(Qt::MouseButton b);
    // Low-level keyboard hook: captures Win, Alt+Tab, Alt+Esc, Ctrl+Esc...
    // while the remote view has focus, so they reach the remote computer.
    void updateKeyboardHook();
    void installKeyboardHook(bool on);
    bool handleHookKey(quint32 virtualKey, quint32 scanCode, bool down);
    static long long __stdcall keyboardHookProc(int code, unsigned long long wParam, long long lParam);

    QPointer<ViewerSession> m_session;
    QImage m_frame;
    bool m_newFrame = false;
    bool m_control = true;
    bool m_smooth = true;
    QPoint m_lastSent{-1, -1};
    QSet<quint8> m_heldButtons;
    QSet<quint64> m_heldKeys;
    QMetaObject::Connection m_windowActiveConnection;
};
