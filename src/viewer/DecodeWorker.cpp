#include "DecodeWorker.h"
#include "H264Decoder.h"

#include <windows.h>
#include <objbase.h>

DecodeWorker::DecodeWorker()
    : m_decoder(std::make_unique<H264Decoder>())
{
}

DecodeWorker::~DecodeWorker()
{
    m_decoder.reset();
    if (m_comInitialized)
        CoUninitialize();
}

void DecodeWorker::ensureCom()
{
    if (!m_comInitialized) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        m_comInitialized = true;
    }
}

void DecodeWorker::reset(int width, int height)
{
    ensureCom();
    m_width = width;
    m_height = height;
    m_decoder->close();
    m_waitingForKey = true;
    QString err;
    if (!m_decoder->open(width, height, &err))
        emit decodeFailed(err);
}

void DecodeWorker::decode(const QByteArray &data, bool keyFrame, qint64 timestamp)
{
    --m_queued;
    ensureCom();
    if (!m_decoder->isOpen())
        return;
    if (m_waitingForKey) {
        if (!keyFrame)
            return;
        m_waitingForKey = false;
    }
    QList<QImage> frames;
    QString err;
    if (!m_decoder->decode(data, timestamp, frames, &err)) {
        // Recover: restart the decoder and wait for the next keyframe.
        reset(m_width, m_height);
        emit decodeFailed(err);
        return;
    }
    // Only the newest picture matters for display.
    if (!frames.isEmpty())
        emit frameReady(frames.constLast());
}
