#pragma once

#include "MediaEndpoint.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>

class MessageChannel;
class QLocalServer;

// Runs capture/encode/input in a helper process ("agent") on the active
// console session's desktop. When this process is LocalSystem (the
// service) the agent is started as SYSTEM inside the user's session, which
// lets it follow the UAC secure desktop and the lock/logon screen.
// Otherwise (tests) it is started as a normal child process.
class AgentMedia : public MediaEndpoint
{
    Q_OBJECT
public:
    explicit AgentMedia(QObject *parent = nullptr);
    ~AgentMedia() override;

    void start() override;
    void stop() override;
    void handleViewerMessage(proto::Msg type, const QByteArray &payload) override;
    void setCongested(bool congested) override;
    bool secureAttention() override;

private:
    void launch();
    void terminateAgent();
    void onNewConnection();
    void onAgentMessage(proto::Msg type, const QByteArray &payload);
    void watchdog();
    bool agentAlive() const;

    QLocalServer *m_server;
    QPointer<MessageChannel> m_agent;
    bool m_agentReady = false;
    QByteArray m_token;
    void *m_process = nullptr; // HANDLE
    void *m_job = nullptr;     // HANDLE, kills agents when the service dies
    unsigned long m_session = 0xFFFFFFFF;
    bool m_streaming = false;
    bool m_congested = false;
    QTimer m_watchdog;
    QElapsedTimer m_sinceLaunch;
};
