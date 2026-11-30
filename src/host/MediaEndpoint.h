#pragma once

#include "Protocol.h"

#include <QObject>

// Where the shared screen comes from and where remote input goes.
// LocalMedia does it in-process; AgentMedia (background service) does it
// in a helper process running on the active Windows desktop.
class MediaEndpoint : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    virtual void start() = 0;
    virtual void stop() = 0;
    // VideoFormat/VideoFrame/MonitorList are emitted through toViewer().
    // Accepts RequestKeyFrame, SelectMonitor and input messages.
    virtual void handleViewerMessage(proto::Msg type, const QByteArray &payload) = 0;
    virtual void setCongested(bool congested) = 0;
    // Ctrl+Alt+Del. Only possible from a service (SendSAS).
    virtual bool secureAttention() { return false; }

signals:
    void toViewer(proto::Msg type, const QByteArray &payload);
    void errorOccurred(const QString &message);
};
