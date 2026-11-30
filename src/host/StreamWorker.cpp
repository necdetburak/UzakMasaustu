#include "StreamWorker.h"
#include "ColorConvert.h"
#include "H264Encoder.h"
#include "ScreenCapturer.h"

#include <QElapsedTimer>

#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <vector>

namespace {
constexpr int Fps = 30;
constexpr int FrameIntervalMs = 1000 / Fps;
constexpr qint64 MaxBacklogBytes = 1024 * 1024;

int bitrateFor(int w, int h)
{
    // ~4 bits per 100 pixels per frame at 30 fps; 1080p -> ~8 Mbit/s.
    const qint64 bps = qint64(w) * h * 4;
    return int(std::clamp<qint64>(bps, 2000000, 20000000));
}
} // namespace

StreamWorker::StreamWorker(QObject *parent)
    : QThread(parent)
{
}

StreamWorker::~StreamWorker()
{
    stop();
}

void StreamWorker::stop()
{
    m_stop = true;
    wait();
}

void StreamWorker::run()
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    {
        ScreenCapturer capturer;
        H264Encoder encoder;
        std::vector<uint8_t> bgra;
        std::vector<uint8_t> nv12;
        bool haveFrame = false;
        bool dirty = false;
        bool forceKey = true;
        bool allowHardware = true;
        QString lastError;
        QElapsedTimer clock;
        clock.start();
        qint64 lastEncodeMs = -FrameIntervalMs;

        auto report = [&](const QString &msg) {
            if (msg != lastError) {
                lastError = msg;
                emit errorOccurred(msg);
            }
        };

        while (!m_stop) {
            if (capturer.isOpen() && m_monitor != capturer.monitorIndex()) {
                capturer.close();
                encoder.close();
            }
            if (!capturer.isOpen()) {
                QString err;
                int requested = m_monitor;
                if (!capturer.open(requested, &err)) {
                    report(err);
                    msleep(500);
                    continue;
                }
                H264Encoder::Config cfg;
                cfg.width = capturer.width();
                cfg.height = capturer.height();
                cfg.fps = Fps;
                cfg.bitrate = bitrateFor(cfg.width, cfg.height);
                cfg.allowHardware = allowHardware;
                if (!encoder.open(cfg, &err)) {
                    report(err);
                    capturer.close();
                    msleep(1000);
                    continue;
                }
                lastError.clear();
                nv12.resize(size_t(cfg.width) * cfg.height * 3 / 2);
                haveFrame = false;
                forceKey = true;
                {
                    QVariantList list;
                    for (const auto &m : ScreenCapturer::monitors())
                        list << QVariantMap{{QStringLiteral("x"), m.rect.x()},
                                            {QStringLiteral("y"), m.rect.y()},
                                            {QStringLiteral("width"), m.rect.width()},
                                            {QStringLiteral("height"), m.rect.height()},
                                            {QStringLiteral("primary"), m.primary}};
                    // An out-of-range request fell back to the primary monitor.
                    m_monitor.compare_exchange_strong(requested, capturer.monitorIndex());
                    emit monitorsChanged(list, capturer.monitorIndex());
                }
                emit formatChanged(cfg.width, cfg.height, encoder.name(), capturer.desktopRect());
            }

            const qint64 now = clock.elapsed();
            const qint64 untilNext = qMax<qint64>(0, FrameIntervalMs - (now - lastEncodeMs));
            const int waitMs = dirty ? int(qMin<qint64>(untilNext, 5)) : FrameIntervalMs;

            QString err;
            switch (capturer.acquire(qMax(1, waitMs), bgra, &err)) {
            case ScreenCapturer::Result::NewFrame:
                haveFrame = true;
                dirty = true;
                break;
            case ScreenCapturer::Result::NoChange:
                break;
            case ScreenCapturer::Result::Lost:
                capturer.close();
                encoder.close();
                continue;
            case ScreenCapturer::Result::Error:
                report(err);
                capturer.close();
                encoder.close();
                msleep(200);
                continue;
            }

            if (m_forceKey.exchange(false)) {
                forceKey = true;
                dirty = true;
            }
            if (!haveFrame || !dirty)
                continue;
            if (clock.elapsed() - lastEncodeMs < FrameIntervalMs || m_backlog > MaxBacklogBytes)
                continue;

            const int w = capturer.width();
            const int h = capturer.height();
            color::bgraToNv12(bgra.data(), w * 4, w, h, nv12.data(), nv12.data() + size_t(w) * h);

            lastEncodeMs = clock.elapsed();
            QList<H264Encoder::Packet> packets;
            if (!encoder.encode(nv12.data(), lastEncodeMs * 10'000, forceKey, packets, &err)) {
                if (encoder.isHardware()) {
                    // Some hardware MFTs reject system-memory input; use software.
                    allowHardware = false;
                }
                report(err);
                capturer.close();
                encoder.close();
                continue;
            }
            dirty = false;
            forceKey = false;
            for (const auto &p : std::as_const(packets))
                emit packetReady(p.data, p.keyFrame, p.timestamp);
        }
        encoder.close();
        capturer.close();
    }
    CoUninitialize();
}
