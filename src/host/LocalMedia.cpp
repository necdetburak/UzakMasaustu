#include "LocalMedia.h"
#include "StreamWorker.h"

LocalMedia::LocalMedia(QObject *parent)
    : MediaEndpoint(parent)
{
}

LocalMedia::~LocalMedia()
{
    stop();
}

void LocalMedia::start()
{
    stop();
    m_worker = new StreamWorker(this);
    connect(m_worker, &StreamWorker::monitorsChanged, this, [this](const QVariantList &monitors, int current) {
        emit toViewer(proto::Msg::MonitorList, proto::pack(monitors, qint32(current)));
    });
    connect(m_worker, &StreamWorker::formatChanged, this,
            [this](int w, int h, const QString &encoder, const QRect &desktop) {
                m_input.setTargetRect(desktop);
                emit toViewer(proto::Msg::VideoFormat, proto::pack(qint32(w), qint32(h), encoder));
            });
    connect(m_worker, &StreamWorker::packetReady, this, [this](const QByteArray &data, bool key, qint64 ts) {
        emit toViewer(proto::Msg::VideoFrame, proto::pack(quint8(key ? 1 : 0), ts, data));
    });
    connect(m_worker, &StreamWorker::errorOccurred, this, &MediaEndpoint::errorOccurred);
    m_worker->start(QThread::HighPriority);
}

void LocalMedia::stop()
{
    m_input.releaseAll();
    if (!m_worker)
        return;
    m_worker->disconnect(this);
    m_worker->stop();
    delete m_worker;
    m_worker = nullptr;
}

void LocalMedia::setCongested(bool congested)
{
    if (m_worker)
        m_worker->setCongested(congested);
}

void LocalMedia::handleViewerMessage(proto::Msg type, const QByteArray &payload)
{
    switch (type) {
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
    default:
        applyInput(m_input, type, payload);
        break;
    }
}

void LocalMedia::applyInput(InputInjector &injector, proto::Msg type, const QByteArray &payload)
{
    QDataStream in(payload);
    proto::prepare(in);
    switch (type) {
    case proto::Msg::MouseMove: {
        quint16 x, y;
        in >> x >> y;
        if (in.status() == QDataStream::Ok)
            injector.mouseMove(x, y);
        break;
    }
    case proto::Msg::MouseButton: {
        quint8 b;
        bool down;
        in >> b >> down;
        if (in.status() == QDataStream::Ok)
            injector.mouseButton(b, down);
        break;
    }
    case proto::Msg::MouseWheel: {
        qint16 dx, dy;
        in >> dx >> dy;
        if (in.status() == QDataStream::Ok)
            injector.wheel(dx, dy);
        break;
    }
    case proto::Msg::Key: {
        quint32 vk, scan;
        bool down;
        in >> vk >> scan >> down;
        if (in.status() == QDataStream::Ok)
            injector.key(vk, scan, down);
        break;
    }
    default:
        break;
    }
}
