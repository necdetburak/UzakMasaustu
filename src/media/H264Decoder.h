#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QString>
#include <memory>

// H.264 (Annex-B) decoder using the Media Foundation software decoder MFT.
// Produces RGB32 QImages. COM must be initialized on the calling thread.
class H264Decoder
{
public:
    H264Decoder();
    ~H264Decoder();

    // width/height: the real picture size (the decoder may pad to 16).
    bool open(int width, int height, QString *error);
    void close();
    bool isOpen() const;

    bool decode(const QByteArray &annexB, qint64 timestamp, QList<QImage> &frames, QString *error);

private:
    struct Private;
    std::unique_ptr<Private> d;
};
