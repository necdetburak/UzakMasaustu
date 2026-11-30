#include "H264Decoder.h"
#include "ColorConvert.h"
#include "MfUtil.h"

using namespace mf;

struct H264Decoder::Private {
    ComPtr<IMFTransform> transform;
    int displayWidth = 0;
    int displayHeight = 0;
    int frameWidth = 0;  // decoded (possibly padded) size
    int frameHeight = 0;
    int stride = 0;
    DWORD outputSize = 0;
    bool providesSamples = false;

    HRESULT selectOutputType();
    bool drain(QList<QImage> &frames, QString *error);
    QImage toImage(IMFSample *sample);
};

H264Decoder::H264Decoder()
    : d(std::make_unique<Private>())
{
}

H264Decoder::~H264Decoder()
{
    close();
}

bool H264Decoder::isOpen() const
{
    return d->transform != nullptr;
}

void H264Decoder::close()
{
    if (d->transform)
        d->transform->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING, 0);
    d->transform.Reset();
}

bool H264Decoder::open(int width, int height, QString *error)
{
    close();
    d->displayWidth = width;
    d->displayHeight = height;

    MFT_REGISTER_TYPE_INFO inType{MFMediaType_Video, MFVideoFormat_H264};
    IMFActivate **activates = nullptr;
    UINT32 count = 0;
    HRESULT hr = MFTEnumEx(MFT_CATEGORY_VIDEO_DECODER,
                           MFT_ENUM_FLAG_SYNCMFT | MFT_ENUM_FLAG_LOCALMFT | MFT_ENUM_FLAG_SORTANDFILTER, &inType,
                           nullptr, &activates, &count);
    if (FAILED(hr) || count == 0) {
        *error = QStringLiteral("No H.264 decoder is available. On Windows \"N\" editions install the Media "
                                "Feature Pack.");
        if (activates)
            CoTaskMemFree(activates);
        return false;
    }
    hr = activates[0]->ActivateObject(IID_PPV_ARGS(&d->transform));
    for (UINT32 i = 0; i < count; ++i)
        activates[i]->Release();
    CoTaskMemFree(activates);
    if (FAILED(hr)) {
        *error = hrText("Activating H.264 decoder", hr);
        return false;
    }

    ComPtr<IMFAttributes> attrs;
    if (SUCCEEDED(d->transform->GetAttributes(&attrs)))
        attrs->SetUINT32(MF_LOW_LATENCY, TRUE);
    ComPtr<ICodecAPI> api;
    if (SUCCEEDED(d->transform.As(&api)))
        setCodecBool(api.Get(), CODECAPI_AVLowLatencyMode, true);

    ComPtr<IMFMediaType> in;
    MFCreateMediaType(&in);
    in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    MFSetAttributeSize(in.Get(), MF_MT_FRAME_SIZE, UINT32(width), UINT32(height));
    hr = d->transform->SetInputType(0, in.Get(), 0);
    if (SUCCEEDED(hr))
        hr = d->selectOutputType();
    if (SUCCEEDED(hr))
        hr = d->transform->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    if (SUCCEEDED(hr))
        hr = d->transform->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    if (FAILED(hr)) {
        *error = hrText("Configuring H.264 decoder", hr);
        close();
        return false;
    }
    return true;
}

HRESULT H264Decoder::Private::selectOutputType()
{
    HRESULT hr = E_FAIL;
    for (DWORD i = 0;; ++i) {
        ComPtr<IMFMediaType> t;
        if (FAILED(transform->GetOutputAvailableType(0, i, &t)))
            break;
        GUID sub{};
        t->GetGUID(MF_MT_SUBTYPE, &sub);
        if (sub != MFVideoFormat_NV12)
            continue;
        hr = transform->SetOutputType(0, t.Get(), 0);
        if (FAILED(hr))
            return hr;
        UINT32 w = 0, h = 0;
        MFGetAttributeSize(t.Get(), MF_MT_FRAME_SIZE, &w, &h);
        frameWidth = int(w);
        frameHeight = int(h);
        UINT32 s = 0;
        if (SUCCEEDED(t->GetUINT32(MF_MT_DEFAULT_STRIDE, &s)) && int(s) > 0)
            stride = int(s);
        else
            stride = frameWidth;
        MFT_OUTPUT_STREAM_INFO info{};
        transform->GetOutputStreamInfo(0, &info);
        providesSamples =
            (info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
        outputSize = info.cbSize ? info.cbSize : DWORD(stride * frameHeight * 3 / 2);
        return S_OK;
    }
    return hr;
}

QImage H264Decoder::Private::toImage(IMFSample *sample)
{
    ComPtr<IMFMediaBuffer> buffer;
    if (FAILED(sample->ConvertToContiguousBuffer(&buffer)))
        return {};

    const int w = qMin(displayWidth > 0 ? displayWidth : frameWidth, frameWidth) & ~1;
    const int h = qMin(displayHeight > 0 ? displayHeight : frameHeight, frameHeight) & ~1;
    if (w <= 0 || h <= 0)
        return {};

    BYTE *base = nullptr;
    LONG pitch = 0;
    ComPtr<IMF2DBuffer> buffer2d;
    bool locked2d = false;
    if (SUCCEEDED(buffer.As(&buffer2d)) && SUCCEEDED(buffer2d->Lock2D(&base, &pitch)))
        locked2d = true;
    DWORD len = 0;
    if (!locked2d) {
        if (FAILED(buffer->Lock(&base, nullptr, &len)))
            return {};
        pitch = stride;
    }
    QImage img;
    if (pitch > 0 && (locked2d || len >= DWORD(pitch * frameHeight * 3 / 2))) {
        img = QImage(w, h, QImage::Format_RGB32);
        const uint8_t *y = base;
        const uint8_t *uv = base + size_t(pitch) * size_t(frameHeight);
        color::nv12ToRgb32(y, int(pitch), uv, int(pitch), w, h, img.bits(), int(img.bytesPerLine()));
    }
    if (locked2d)
        buffer2d->Unlock2D();
    else
        buffer->Unlock();
    return img;
}

bool H264Decoder::Private::drain(QList<QImage> &frames, QString *error)
{
    for (;;) {
        MFT_OUTPUT_DATA_BUFFER ob{};
        ob.dwStreamID = 0;
        ComPtr<IMFSample> own;
        if (!providesSamples) {
            if (FAILED(makeEmptySample(outputSize, own))) {
                *error = QStringLiteral("Allocating decoder output failed");
                return false;
            }
            ob.pSample = own.Get();
        }
        DWORD status = 0;
        HRESULT hr = transform->ProcessOutput(0, 1, &ob, &status);
        if (ob.pEvents)
            ob.pEvents->Release();
        ComPtr<IMFSample> sample;
        if (providesSamples && ob.pSample)
            sample.Attach(ob.pSample);
        else
            sample = own;

        if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT)
            return true;
        if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
            hr = selectOutputType();
            if (FAILED(hr)) {
                *error = hrText("Decoder format change", hr);
                return false;
            }
            continue;
        }
        if (FAILED(hr)) {
            *error = hrText("Decoder ProcessOutput", hr);
            return false;
        }
        if (sample) {
            QImage img = toImage(sample.Get());
            if (!img.isNull())
                frames << img;
        }
    }
}

bool H264Decoder::decode(const QByteArray &annexB, qint64 timestamp, QList<QImage> &frames, QString *error)
{
    if (!d->transform) {
        *error = QStringLiteral("Decoder not open");
        return false;
    }
    ComPtr<IMFSample> sample;
    HRESULT hr = makeSample(annexB.constData(), DWORD(annexB.size()), sample);
    if (FAILED(hr)) {
        *error = hrText("Creating decoder sample", hr);
        return false;
    }
    sample->SetSampleTime(timestamp);

    hr = d->transform->ProcessInput(0, sample.Get(), 0);
    if (hr == MF_E_NOTACCEPTING) {
        if (!d->drain(frames, error))
            return false;
        hr = d->transform->ProcessInput(0, sample.Get(), 0);
    }
    if (FAILED(hr)) {
        *error = hrText("Decoder ProcessInput", hr);
        return false;
    }
    return d->drain(frames, error);
}
