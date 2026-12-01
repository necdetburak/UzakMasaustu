#include "ServiceHost.h"
#include "AgentMedia.h"
#include "HostCore.h"
#include "MessageChannel.h"
#include "WinService.h"

#include <QLocalServer>
#include <QLocalSocket>

#include <windows.h>

namespace {
constexpr qint64 RelayPauseBytes = 4 * 1024 * 1024;
}

ServiceHost::ServiceHost(QObject *parent)
    : QObject(parent)
    , m_settings(winsvc::dataDir() + QStringLiteral("/service.ini"), QSettings::IniFormat)
    , m_media(new AgentMedia(this))
    , m_core(new HostCore(m_media, &m_settings, this))
    , m_control(new QLocalServer(this))
{
    connect(m_core, &HostCore::changed, this, &ServiceHost::broadcastStatus);
    connect(m_core, &HostCore::fileMessage, this, &ServiceHost::onViewerFileMessage);
    connect(m_core, &HostCore::viewerFlushed, this, &ServiceHost::updateFlowControl);
    connect(m_core, &HostCore::viewerConnectedChanged, this, &ServiceHost::updateFlowControl);

    // Any local user may connect; clients outside the active console
    // session are rejected in onNewClient().
    m_control->setSocketOptions(QLocalServer::WorldAccessOption);
    connect(m_control, &QLocalServer::newConnection, this, &ServiceHost::onNewClient);
    if (!m_control->listen(QString::fromLatin1(proto::ControlPipeName)))
        qWarning("Control pipe: %s", qPrintable(m_control->errorString()));

    if (m_core->wantEnabled())
        m_core->setEnabled(true);
    qInfo("Service started; sharing %s", m_core->enabled() ? "enabled" : "disabled");
}

ServiceHost::~ServiceHost()
{
    for (const auto &c : std::as_const(m_clients)) {
        if (c)
            c->disconnect(this);
    }
    // QObject deletes children in creation order, which would destroy the
    // media endpoint before the core that still uses it (crash on service
    // stop, after which the SCM restarted the service). Tear down explicitly:
    // core first, then media, while m_settings is still alive.
    delete m_core;
    m_core = nullptr;
    delete m_media;
    m_media = nullptr;
}

bool ServiceHost::clientInActiveSession(qintptr pipeHandle) const
{
    ULONG pid = 0;
    if (!GetNamedPipeClientProcessId(reinterpret_cast<HANDLE>(pipeHandle), &pid))
        return false;
    DWORD session = 0;
    if (!ProcessIdToSessionId(pid, &session))
        return false;
    return session == WTSGetActiveConsoleSessionId();
}

void ServiceHost::onNewClient()
{
    while (QLocalSocket *s = m_control->nextPendingConnection()) {
        if (!clientInActiveSession(s->socketDescriptor())) {
            qWarning("Rejected control client outside the active console session");
            s->abort();
            s->deleteLater();
            continue;
        }
        auto *client = new MessageChannel(s, this);
        m_clients << client;
        connect(client, &MessageChannel::messageReceived, this,
                [this, client](proto::Msg t, const QByteArray &p) { onClientMessage(client, t, p); });
        connect(client, &MessageChannel::closed, this, [this, client] {
            m_clients.removeAll(client);
            client->deleteLater();
        });
        client->sendPacked(proto::Msg::Status, m_core->snapshot());
    }
}

void ServiceHost::broadcastStatus()
{
    const QByteArray payload = proto::pack(m_core->snapshot());
    for (const auto &c : std::as_const(m_clients)) {
        if (c)
            c->send(proto::Msg::Status, payload);
    }
}

MessageChannel *ServiceHost::fileClient() const
{
    // The most recently connected UI receives files.
    for (auto it = m_clients.crbegin(); it != m_clients.crend(); ++it) {
        if (*it && (*it)->isOpen())
            return *it;
    }
    return nullptr;
}

void ServiceHost::onViewerFileMessage(proto::Msg type, const QByteArray &payload)
{
    if (MessageChannel *ui = fileClient()) {
        ui->send(type, payload);
        return;
    }
    // Nobody is logged in to receive it.
    if (type == proto::Msg::FileBegin) {
        QDataStream in(payload);
        proto::prepare(in);
        quint32 id = 0;
        in >> id;
        m_core->sendToViewer(proto::Msg::FileReject, proto::pack(id));
    }
}

void ServiceHost::updateFlowControl()
{
    const bool pause = m_core->viewerConnected() && m_core->viewerPendingBytes() > RelayPauseBytes;
    for (const auto &c : std::as_const(m_clients)) {
        if (c)
            c->setPaused(pause);
    }
}

void ServiceHost::onClientMessage(MessageChannel *client, proto::Msg type, const QByteArray &payload)
{
    QDataStream in(payload);
    proto::prepare(in);
    switch (type) {
    case proto::Msg::SetEnabled: {
        bool on = false;
        in >> on;
        m_core->setEnabled(on);
        break;
    }
    case proto::Msg::SetAllowControl: {
        bool on = false;
        in >> on;
        m_core->setAllowControl(on);
        break;
    }
    case proto::Msg::SetLanOnly: {
        bool on = true;
        in >> on;
        m_core->setLanOnly(on);
        break;
    }
    case proto::Msg::SetPassword: {
        QString pw;
        in >> pw;
        m_core->setPassword(pw);
        break;
    }
    case proto::Msg::RegeneratePin:
        m_core->regeneratePin();
        break;
    case proto::Msg::DisconnectViewer:
        m_core->disconnectViewer();
        break;
    case proto::Msg::FileBegin:
    case proto::Msg::FileChunk:
    case proto::Msg::FileEnd:
    case proto::Msg::FileAbort:
    case proto::Msg::FileReject:
        if (m_core->viewerConnected()) {
            m_core->sendToViewer(type, payload);
            updateFlowControl();
        } else if (type == proto::Msg::FileBegin) {
            quint32 id = 0;
            in >> id;
            client->sendPacked(proto::Msg::FileReject, id);
        }
        break;
    default:
        break;
    }
}
