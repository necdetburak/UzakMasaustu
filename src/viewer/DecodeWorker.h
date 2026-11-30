#pragma once

#include <QImage>
#include <QObject>
#include <atomic>
#include <memory>

class H264Decoder;

// Lives on a dedicated thread; decodes H.264 packets into images.
class DecodeWorker : public QObject
{
    Q_OBJECT
public:
    DecodeWorker();
    ~DecodeWorker() override;

    // Number of packets queued but not yet decoded (thread-safe).
    int queued() const { return m_queued; }
    void enqueued() { ++m_queued; }

public slots:
    void reset(int width, int height);
    void decode(const QByteArray &data, bool keyFrame, qint64 timestamp);

signals:
    void frameReady(const QImage &image);
    void decodeFailed(const QString &message);

private:
    void ensureCom();

    std::unique_ptr<H264Decoder> m_decoder;
    std::atomic_int m_queued{0};
    int m_width = 0;
    int m_height = 0;
    bool m_comInitialized = false;
    bool m_waitingForKey = true;
};
