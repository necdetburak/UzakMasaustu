#include "Agent.h"
#include "InputInjector.h"
#include "LocalMedia.h"
#include "MessageChannel.h"
#include "StreamWorker.h"

#include <QCoreApplication>
#include <QLocalSocket>
#include <QPointer>

#include <windows.h>

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace {

constexpr qint64 PipeCongestedBytes = 8 * 1024 * 1024;

// Injects input from a plain thread (no Qt event loop, hence no windows),
// so it may switch to whatever desktop currently receives input: the
// normal desktop, the UAC secure desktop or the logon screen.
class InputThread
{
public:
    InputThread()
        : m_thread([this] { run(); })
    {
    }
    ~InputThread()
    {
        post([](InputInjector &in) { in.releaseAll(); });
        {
            std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_cv.notify_one();
        m_thread.join();
    }

    void post(std::function<void(InputInjector &)> job)
    {
        {
            std::lock_guard lock(m_mutex);
            m_queue.push_back(std::move(job));
        }
        m_cv.notify_one();
    }

private:
    void syncDesktop()
    {
        HDESK input = OpenInputDesktop(0, FALSE, GENERIC_ALL);
        if (!input)
            return;
        wchar_t name[256] = {};
        DWORD len = 0;
        GetUserObjectInformationW(input, UOI_NAME, name, sizeof name, &len);
        if (m_desktopName != name && SetThreadDesktop(input)) {
            if (m_desktop)
                CloseDesktop(m_desktop);
            m_desktop = input;
            m_desktopName = name;
            return;
        }
        CloseDesktop(input);
    }

    void run()
    {
        InputInjector injector;
        for (;;) {
            std::deque<std::function<void(InputInjector &)>> batch;
            {
                std::unique_lock lock(m_mutex);
                m_cv.wait(lock, [this] { return m_stop || !m_queue.empty(); });
                batch.swap(m_queue);
                if (batch.empty() && m_stop)
                    break;
            }
            syncDesktop();
            for (auto &job : batch)
                job(injector);
        }
        if (m_desktop)
            CloseDesktop(m_desktop);
    }

    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::deque<std::function<void(InputInjector &)>> m_queue;
    bool m_stop = false;
    HDESK m_desktop = nullptr;
    std::wstring m_desktopName;
    std::thread m_thread;
};

class AgentClient : public QObject
{
public:
    AgentClient(const QString &pipeName, const QByteArray &token)
    {
        auto *socket = new QLocalSocket;
        socket->connectToServer(pipeName);
        if (!socket->waitForConnected(5000)) {
            qWarning("Agent: cannot connect to %s: %s", qPrintable(pipeName), qPrintable(socket->errorString()));
            delete socket;
            QMetaObject::invokeMethod(qApp, [] { QCoreApplication::exit(2); }, Qt::QueuedConnection);
            return;
        }
        m_channel = new MessageChannel(socket, this);
        connect(m_channel, &MessageChannel::messageReceived, this, &AgentClient::onMessage);
        connect(m_channel, &MessageChannel::closed, this, [this] {
            stopStreaming();
            QCoreApplication::quit();
        });
        connect(m_channel, &MessageChannel::bytesFlushed, this, &AgentClient::updateCongestion);
        m_channel->sendPacked(proto::Msg::AgentHello, token);
    }

    ~AgentClient() override { stopStreaming(); }

private:
    void startStreaming()
    {
        stopStreaming();
        m_worker = new StreamWorker(this);
        connect(m_worker, &StreamWorker::monitorsChanged, this, [this](const QVariantList &monitors, int current) {
            if (m_channel)
                m_channel->sendPacked(proto::Msg::MonitorList, monitors, qint32(current));
        });
        connect(m_worker, &StreamWorker::formatChanged, this,
                [this](int w, int h, const QString &encoder, const QRect &desktop) {
                    m_input.post([desktop](InputInjector &in) { in.setTargetRect(desktop); });
                    if (m_channel)
                        m_channel->sendPacked(proto::Msg::VideoFormat, qint32(w), qint32(h), encoder);
                });
        connect(m_worker, &StreamWorker::packetReady, this, [this](const QByteArray &data, bool key, qint64 ts) {
            if (!m_channel)
                return;
            m_channel->sendPacked(proto::Msg::VideoFrame, quint8(key ? 1 : 0), ts, data);
            updateCongestion();
        });
        connect(m_worker, &StreamWorker::errorOccurred, this, [this](const QString &msg) {
            if (m_channel)
                m_channel->sendPacked(proto::Msg::AgentError, msg);
        });
        updateCongestion();
        m_worker->start(QThread::HighPriority);
    }

    void stopStreaming()
    {
        m_input.post([](InputInjector &in) { in.releaseAll(); });
        if (!m_worker)
            return;
        m_worker->disconnect(this);
        m_worker->stop();
        delete m_worker;
        m_worker = nullptr;
    }

    void updateCongestion()
    {
        if (m_worker)
            m_worker->setCongested(m_viewerCongested
                                   || (m_channel && m_channel->pendingBytes() > PipeCongestedBytes));
    }

    void onMessage(proto::Msg type, const QByteArray &payload)
    {
        switch (type) {
        case proto::Msg::StreamStart:
            startStreaming();
            break;
        case proto::Msg::StreamStop:
            stopStreaming();
            break;
        case proto::Msg::Congestion: {
            QDataStream in(payload);
            proto::prepare(in);
            in >> m_viewerCongested;
            updateCongestion();
            break;
        }
        case proto::Msg::RequestKeyFrame:
            if (m_worker)
                m_worker->requestKeyFrame();
            break;
        case proto::Msg::SelectMonitor: {
            QDataStream in(payload);
            proto::prepare(in);
            qint32 index = 0;
            in >> index;
            if (m_worker && in.status() == QDataStream::Ok && index >= 0 && index < 16)
                m_worker->selectMonitor(index);
            break;
        }
        case proto::Msg::MouseMove:
        case proto::Msg::MouseButton:
        case proto::Msg::MouseWheel:
        case proto::Msg::Key:
            m_input.post([type, payload](InputInjector &in) { LocalMedia::applyInput(in, type, payload); });
            break;
        default:
            break;
        }
    }

    QPointer<MessageChannel> m_channel;
    StreamWorker *m_worker = nullptr;
    InputThread m_input;
    bool m_viewerCongested = false;
};

} // namespace

int runAgent(const QString &pipeName, const QByteArray &token)
{
    // Absolute SendInput coordinates and DXGI rectangles must agree:
    // work in physical pixels.
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    AgentClient client(pipeName, token);
    return QCoreApplication::exec();
}
