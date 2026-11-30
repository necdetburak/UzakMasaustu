#include "AgentMedia.h"
#include "Auth.h"
#include "MessageChannel.h"
#include "WinService.h"

#include <QCoreApplication>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>
#include <QUuid>

#include <windows.h>

namespace {
constexpr int WatchdogMs = 1000;
constexpr int AgentConnectTimeoutMs = 10'000;
constexpr int RelaunchBackoffMs = 2000;
} // namespace

AgentMedia::AgentMedia(QObject *parent)
    : MediaEndpoint(parent)
    , m_server(new QLocalServer(this))
{
    // Only our own account (SYSTEM for the service) may open the pipe.
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(m_server, &QLocalServer::newConnection, this, &AgentMedia::onNewConnection);

    m_job = CreateJobObjectW(nullptr, nullptr);
    if (m_job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
        info.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(m_job, JobObjectExtendedLimitInformation, &info, sizeof info);
    }

    m_watchdog.setInterval(WatchdogMs);
    connect(&m_watchdog, &QTimer::timeout, this, &AgentMedia::watchdog);
}

AgentMedia::~AgentMedia()
{
    m_streaming = false;
    terminateAgent();
    if (m_job)
        CloseHandle(m_job);
}

void AgentMedia::start()
{
    m_streaming = true;
    if (!agentAlive())
        launch();
    else if (m_agentReady)
        m_agent->send(proto::Msg::StreamStart);
    m_watchdog.start();
}

void AgentMedia::stop()
{
    m_streaming = false;
    m_watchdog.stop();
    // The agent releases held keys and exits when its pipe closes.
    terminateAgent();
}

void AgentMedia::setCongested(bool congested)
{
    m_congested = congested;
    if (m_agentReady)
        m_agent->sendPacked(proto::Msg::Congestion, congested);
}

void AgentMedia::handleViewerMessage(proto::Msg type, const QByteArray &payload)
{
    if (m_agentReady)
        m_agent->send(type, payload);
}

bool AgentMedia::secureAttention()
{
    using SendSasFn = void(WINAPI *)(BOOL);
    static HMODULE sas = LoadLibraryW(L"sas.dll");
    if (!sas)
        return false;
    auto fn = reinterpret_cast<SendSasFn>(reinterpret_cast<void *>(GetProcAddress(sas, "SendSAS")));
    if (!fn)
        return false;
    fn(FALSE); // FALSE: called from a service
    return true;
}

bool AgentMedia::agentAlive() const
{
    return m_process && WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT;
}

void AgentMedia::launch()
{
    terminateAgent();

    m_token = auth::randomBytes(32);
    const QString pipe = QLatin1String(proto::AgentPipePrefix) + QUuid::createUuid().toString(QUuid::Id128);
    m_server->close();
    if (!m_server->listen(pipe)) {
        emit errorOccurred(QStringLiteral("Agent pipe: %1").arg(m_server->errorString()));
        return;
    }

    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    std::wstring cmd = QStringLiteral("\"%1\" --agent %2 %3")
                           .arg(exe, pipe, QString::fromLatin1(m_token.toHex()))
                           .toStdWString();
    const std::wstring workDir = QDir::toNativeSeparators(QCoreApplication::applicationDirPath()).toStdWString();

    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.lpDesktop = const_cast<LPWSTR>(L"winsta0\\default");
    PROCESS_INFORMATION pi{};
    const DWORD flags = CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT;
    BOOL ok = FALSE;

    if (winsvc::isLocalSystem()) {
        // SYSTEM token moved into the interactive console session.
        const DWORD session = WTSGetActiveConsoleSessionId();
        if (session == 0xFFFFFFFF) {
            emit errorOccurred(QStringLiteral("No active console session"));
            return;
        }
        HANDLE self = nullptr;
        HANDLE dup = nullptr;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_ALL_ACCESS, &self)
            && DuplicateTokenEx(self, MAXIMUM_ALLOWED, nullptr, SecurityImpersonation, TokenPrimary, &dup)) {
            DWORD sid = session;
            if (SetTokenInformation(dup, TokenSessionId, &sid, sizeof sid))
                ok = CreateProcessAsUserW(dup, nullptr, cmd.data(), nullptr, nullptr, FALSE, flags, nullptr,
                                          workDir.c_str(), &si, &pi);
        }
        if (dup)
            CloseHandle(dup);
        if (self)
            CloseHandle(self);
        m_session = session;
    } else {
        si.lpDesktop = nullptr;
        ok = CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, flags, nullptr, workDir.c_str(), &si, &pi);
    }

    if (!ok) {
        emit errorOccurred(QStringLiteral("Starting the agent failed (error %1)").arg(GetLastError()));
        m_sinceLaunch.start();
        return;
    }
    if (m_job)
        AssignProcessToJobObject(m_job, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);
    m_process = pi.hProcess;
    m_sinceLaunch.start();
    qInfo("Agent started (pid %lu, session %lu)", pi.dwProcessId, m_session);
}

void AgentMedia::terminateAgent()
{
    m_agentReady = false;
    if (m_agent) {
        m_agent->disconnect(this);
        m_agent->close();
        m_agent->deleteLater();
        m_agent = nullptr;
    }
    if (m_process) {
        // Give it a moment to release keys after its pipe closed.
        if (WaitForSingleObject(m_process, 1500) == WAIT_TIMEOUT)
            TerminateProcess(m_process, 1);
        CloseHandle(m_process);
        m_process = nullptr;
    }
    m_server->close();
}

void AgentMedia::onNewConnection()
{
    while (QLocalSocket *s = m_server->nextPendingConnection()) {
        if (m_agent) {
            s->abort();
            s->deleteLater();
            continue;
        }
        m_agent = new MessageChannel(s, this);
        connect(m_agent, &MessageChannel::messageReceived, this, &AgentMedia::onAgentMessage);
        connect(m_agent, &MessageChannel::closed, this, [this] {
            m_agentReady = false;
            if (m_agent) {
                m_agent->deleteLater();
                m_agent = nullptr;
            }
        });
    }
}

void AgentMedia::onAgentMessage(proto::Msg type, const QByteArray &payload)
{
    if (!m_agentReady) {
        QDataStream in(payload);
        proto::prepare(in);
        QByteArray token;
        in >> token;
        if (type != proto::Msg::AgentHello || !auth::constantTimeEqual(token, m_token)) {
            m_agent->close();
            return;
        }
        m_agentReady = true;
        m_server->close(); // one agent per launch
        if (m_streaming) {
            m_agent->sendPacked(proto::Msg::Congestion, m_congested);
            m_agent->send(proto::Msg::StreamStart);
        }
        return;
    }

    switch (type) {
    case proto::Msg::VideoFormat:
    case proto::Msg::VideoFrame:
    case proto::Msg::MonitorList:
        emit toViewer(type, payload);
        break;
    case proto::Msg::AgentError: {
        QDataStream in(payload);
        proto::prepare(in);
        QString msg;
        in >> msg;
        emit errorOccurred(msg);
        break;
    }
    default:
        break;
    }
}

void AgentMedia::watchdog()
{
    if (!m_streaming)
        return;
    const bool sessionChanged =
        winsvc::isLocalSystem() && m_process && WTSGetActiveConsoleSessionId() != m_session;
    const bool dead = !agentAlive();
    const bool stuck = agentAlive() && !m_agentReady && m_sinceLaunch.isValid()
        && m_sinceLaunch.elapsed() > AgentConnectTimeoutMs;
    if (!(sessionChanged || dead || stuck))
        return;
    if (m_sinceLaunch.isValid() && m_sinceLaunch.elapsed() < RelaunchBackoffMs)
        return;
    qInfo("Restarting agent (sessionChanged=%d dead=%d stuck=%d)", sessionChanged, dead, stuck);
    launch();
}
