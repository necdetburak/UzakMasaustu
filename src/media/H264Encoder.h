#pragma once

#include <QByteArray>
#include <QList>
#include <QString>
#include <cstdint>
#include <memory>

// H.264 encoder built on a Media Foundation Transform. Prefers a hardware
// MFT (NVENC / Quick Sync / AMF, asynchronous) and falls back to the
// Microsoft software encoder. Input is NV12. Single-threaded use, COM
// must be initialized on the calling thread.
class H264Encoder
{
public:
    struct Config {
        int width = 0;
        int height = 0;
        int fps = 30;
        int bitrate = 8'000'000;
        bool allowHardware = true;
    };
    struct Packet {
        QByteArray data; // Annex-B byte stream
        bool keyFrame = false;
        qint64 timestamp = 0; // 100 ns units
    };

    H264Encoder();
    ~H264Encoder();

    bool open(const Config &config, QString *error);
    void close();
    bool isOpen() const;
    bool isHardware() const;
    QString name() const;

    // nv12: width*height luma followed by width*height/2 interleaved chroma.
    bool encode(const uint8_t *nv12, qint64 timestamp, bool forceKeyFrame, QList<Packet> &out, QString *error);

private:
    struct Private;
    std::unique_ptr<Private> d;
};
