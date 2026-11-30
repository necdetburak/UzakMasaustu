#pragma once

#include "Protocol.h"

#include <QList>
#include <QObject>
#include <QPointer>
#include <QSettings>

class AgentMedia;
class HostCore;
class MessageChannel;
class QLocalServer;

// The background service: hosts connections with AgentMedia and serves
// the desktop UI over a local control pipe (status, settings, and file
// transfers relayed between the viewer and the logged-in user's UI).
class ServiceHost : public QObject
{
    Q_OBJECT
public:
    explicit ServiceHost(QObject *parent = nullptr);
    ~ServiceHost() override;

private:
    void onNewClient();
    void onClientMessage(MessageChannel *client, proto::Msg type, const QByteArray &payload);
    void onViewerFileMessage(proto::Msg type, const QByteArray &payload);
    void broadcastStatus();
    void updateFlowControl();
    bool clientInActiveSession(qintptr pipeHandle) const;
    MessageChannel *fileClient() const;

    QSettings m_settings;
    AgentMedia *m_media;
    HostCore *m_core;
    QLocalServer *m_control;
    QList<QPointer<MessageChannel>> m_clients;
};
