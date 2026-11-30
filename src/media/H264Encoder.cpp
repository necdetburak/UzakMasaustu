#include "H264Encoder.h"
#include "MfUtil.h"

using namespace mf;

struct H264Encoder::Private {
    Config config;
    ComPtr<IMFTransform> transform;
    ComPtr<IMFMediaEventGenerator> events; // async (hardware) MFTs only
    ComPtr<ICodecAPI> codecApi;
    DWORD inputId = 0;
    DWORD outputId = 0;
    bool async = false;
    bool hardware = false;
    bool providesSamples = false;
    DWORD outputSize = 0;
    int pendingNeedInput = 0;
    QString name;
    QByteArray sequenceHeader;

    bool tryOpen(bool hw, QString *error);
    bool configure(IMFActivate *activate, bool hw, QString *error);
    HRESULT setTypes();
    bool drainOneOutput(QList<Packet> &out, QString *error, bool *needMoreInput);
    bool pumpEvent(bool block, QList<Packet> &out, QString *error, bool *gotOutput);
    void release();
};

H264Encoder::H264Encoder()
    : d(std::make_unique<Private>())
{
}

H264Encoder::~H264Encoder()
{
    close();
}

bool H264Encoder::isOpen() const { return d->transform != nullptr; }
bool H264Encoder::isHardware() const { return d->hardware; }
QString H264Encoder::name() const { return d->name; }

void H264Encoder::close()
{
    d->release();
}

void H264Encoder::Private::release()
{
    if (transform) {
        transform->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
        transform->ProcessMessage(MFT_MESSAGE_NOTIFY_END_STREAMING, 0);
    }
    if (events) {
        if (ComPtr<IMFShutdown> shutdown; SUCCEEDED(transform.As(&shutdown)))
            shutdown->Shutdown();
    }
    codecApi.Reset();
    events.Reset();
    transform.Reset();
    async = hardware = providesSamples = false;
    pendingNeedInput = 0;
    sequenceHeader.clear();
    name.clear();
}

bool H264Encoder::open(const Config &config, QString *error)
{
    close();
    d->config = config;
    if (config.width <= 0 || config.height <= 0 || (config.width & 1) || (config.height & 1)) {
        *error = QStringLiteral("Invalid frame size %1x%2").arg(config.width).arg(config.height);
        return false;
    }
    QString hwError;
    if (config.allowHardware && d->tryOpen(true, &hwError))
        return true;
    d->release();
    if (d->tryOpen(false, error))
        return true;
    if (!hwError.isEmpty())
        *error = hwError + QStringLiteral("; ") + *error;
    return false;
}

bool H264Encoder::Private::tryOpen(bool hw, QString *error)
{
    MFT_REGISTER_TYPE_INFO inType{MFMediaType_Video, MFVideoFormat_NV12};
    MFT_REGISTER_TYPE_INFO outType{MFMediaType_Video, MFVideoFormat_H264};
    const UINT32 flags = (hw ? (MFT_ENUM_FLAG_HARDWARE | MFT_ENUM_FLAG_ASYNCMFT) : MFT_ENUM_FLAG_SYNCMFT)
        | MFT_ENUM_FLAG_LOCALMFT | MFT_ENUM_FLAG_SORTANDFILTER;
    IMFActivate **activates = nullptr;
    UINT32 count = 0;
    HRESULT hr = MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, flags, &inType, &outType, &activates, &count);
    if (FAILED(hr) || count == 0) {
        *error = hw ? QStringLiteral("No hardware H.264 encoder") : hrText("MFTEnumEx (H.264 encoder)", hr);
        if (activates)
            CoTaskMemFree(activates);
        return false;
    }
    bool ok = false;
    for (UINT32 i = 0; i < count; ++i) {
        if (!ok) {
            ok = configure(activates[i], hw, error);
            if (!ok)
                release();
        }
        activates[i]->Release();
    }
    CoTaskMemFree(activates);
    return ok;
}

bool H264Encoder::Private::configure(IMFActivate *activate, bool hw, QString *error)
{
    name = friendlyName(activate);
    HRESULT hr = activate->ActivateObject(IID_PPV_ARGS(&transform));
    if (FAILED(hr)) {
        *error = hrText("ActivateObject", hr);
        return false;
    }

    ComPtr<IMFAttributes> attrs;
    if (SUCCEEDED(transform->GetAttributes(&attrs))) {
        UINT32 isAsync = FALSE;
        if (SUCCEEDED(attrs->GetUINT32(MF_TRANSFORM_ASYNC, &isAsync)) && isAsync) {
            async = true;
            attrs->SetUINT32(MF_TRANSFORM_ASYNC_UNLOCK, TRUE);
        }
        attrs->SetUINT32(MF_LOW_LATENCY, TRUE);
    }
    if (async) {
        hr = transform.As(&events);
        if (FAILED(hr)) {
            *error = hrText("IMFMediaEventGenerator", hr);
            return false;
        }
    }
    hardware = hw;

    hr = transform->GetStreamIDs(1, &inputId, 1, &outputId);
    if (hr == E_NOTIMPL) {
        inputId = 0;
        outputId = 0;
    }

    transform.As(&codecApi);
    const Config &c = config;
    setCodecUInt(codecApi.Get(), CODECAPI_AVEncCommonRateControlMode, eAVEncCommonRateControlMode_CBR);
    setCodecUInt(codecApi.Get(), CODECAPI_AVEncCommonMeanBitRate, ULONG(c.bitrate));
    setCodecBool(codecApi.Get(), CODECAPI_AVLowLatencyMode, true);
    setCodecUInt(codecApi.Get(), CODECAPI_AVEncMPVGOPSize, ULONG(c.fps * 10));
    setCodecUInt(codecApi.Get(), CODECAPI_AVEncMPVDefaultBPictureCount, 0);
    setCodecUInt(codecApi.Get(), CODECAPI_AVEncCommonQualityVsSpeed, hw ? 50 : 20);

    hr = setTypes();
    if (FAILED(hr)) {
        *error = hrText("Setting encoder media types", hr);
        return false;
    }

    MFT_OUTPUT_STREAM_INFO info{};
    transform->GetOutputStreamInfo(outputId, &info);
    providesSamples = (info.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
    outputSize = info.cbSize ? info.cbSize : DWORD(c.width * c.height * 3 / 2);

    ComPtr<IMFMediaType> current;
    if (SUCCEEDED(transform->GetOutputCurrentType(outputId, &current))) {
        UINT32 blobSize = 0;
        if (SUCCEEDED(current->GetBlobSize(MF_MT_MPEG_SEQUENCE_HEADER, &blobSize)) && blobSize > 0) {
            sequenceHeader.resize(int(blobSize));
            current->GetBlob(MF_MT_MPEG_SEQUENCE_HEADER, reinterpret_cast<UINT8 *>(sequenceHeader.data()), blobSize,
                             nullptr);
        }
    }

    transform->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH, 0);
    hr = transform->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
    if (SUCCEEDED(hr))
        hr = transform->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);
    if (FAILED(hr)) {
        *error = hrText("Starting encoder", hr);
        return false;
    }
    pendingNeedInput = 0;
    return true;
}

HRESULT H264Encoder::Private::setTypes()
{
    const Config &c = config;
    ComPtr<IMFMediaType> out;
    HRESULT hr = MFCreateMediaType(&out);
    if (FAILED(hr))
        return hr;
    out->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    out->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264);
    out->SetUINT32(MF_MT_AVG_BITRATE, UINT32(c.bitrate));
    MFSetAttributeSize(out.Get(), MF_MT_FRAME_SIZE, UINT32(c.width), UINT32(c.height));
    MFSetAttributeRatio(out.Get(), MF_MT_FRAME_RATE, UINT32(c.fps), 1);
    MFSetAttributeRatio(out.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    out->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    out->SetUINT32(MF_MT_MPEG2_PROFILE, eAVEncH264VProfile_Main);
    hr = transform->SetOutputType(outputId, out.Get(), 0);
    if (FAILED(hr))
        return hr;

    ComPtr<IMFMediaType> in;
    hr = MFCreateMediaType(&in);
    if (FAILED(hr))
        return hr;
    in->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
    in->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
    MFSetAttributeSize(in.Get(), MF_MT_FRAME_SIZE, UINT32(c.width), UINT32(c.height));
    MFSetAttributeRatio(in.Get(), MF_MT_FRAME_RATE, UINT32(c.fps), 1);
    MFSetAttributeRatio(in.Get(), MF_MT_PIXEL_ASPECT_RATIO, 1, 1);
    in->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
    hr = transform->SetInputType(inputId, in.Get(), 0);
    if (SUCCEEDED(hr))
        return hr;

    // Some MFTs only accept one of their own advertised input types.
    for (DWORD i = 0;; ++i) {
        ComPtr<IMFMediaType> avail;
        if (FAILED(transform->GetInputAvailableType(inputId, i, &avail)))
            break;
        GUID sub{};
        avail->GetGUID(MF_MT_SUBTYPE, &sub);
        if (sub != MFVideoFormat_NV12)
            continue;
        MFSetAttributeSize(avail.Get(), MF_MT_FRAME_SIZE, UINT32(c.width), UINT32(c.height));
        MFSetAttributeRatio(avail.Get(), MF_MT_FRAME_RATE, UINT32(c.fps), 1);
        if (SUCCEEDED(hr = transform->SetInputType(inputId, avail.Get(), 0)))
            return hr;
    }
    return hr;
}

bool H264Encoder::Private::drainOneOutput(QList<Packet> &out, QString *error, bool *needMoreInput)
{
    *needMoreInput = false;
    MFT_OUTPUT_DATA_BUFFER ob{};
    ob.dwStreamID = outputId;
    ComPtr<IMFSample> own;
    if (!providesSamples) {
        if (FAILED(makeEmptySample(outputSize, own))) {
            *error = QStringLiteral("Allocating encoder output failed");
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

    if (hr == MF_E_TRANSFORM_NEED_MORE_INPUT) {
        *needMoreInput = true;
        return true;
    }
    if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
        ComPtr<IMFMediaType> t;
        if (SUCCEEDED(transform->GetOutputAvailableType(outputId, 0, &t)))
            transform->SetOutputType(outputId, t.Get(), 0);
        return true;
    }
    if (FAILED(hr)) {
        *error = hrText("Encoder ProcessOutput", hr);
        return false;
    }
    if (!sample)
        return true;

    Packet p;
    p.data = sampleBytes(sample.Get());
    LONGLONG ts = 0;
    sample->GetSampleTime(&ts);
    p.timestamp = ts;
    p.keyFrame = MFGetAttributeUINT32(sample.Get(), MFSampleExtension_CleanPoint, FALSE) != FALSE;
    bool hasSps = false;
    bool hasIdr = false;
    forEachNal(p.data, [&](int type) {
        hasSps |= type == 7;
        hasIdr |= type == 5;
    });
    p.keyFrame = p.keyFrame || hasIdr;
    if (p.keyFrame && !hasSps && !sequenceHeader.isEmpty())
        p.data.prepend(sequenceHeader);
    if (!p.data.isEmpty())
        out << p;
    return true;
}

bool H264Encoder::Private::pumpEvent(bool block, QList<Packet> &out, QString *error, bool *gotOutput)
{
    ComPtr<IMFMediaEvent> ev;
    HRESULT hr = events->GetEvent(block ? 0 : MF_EVENT_FLAG_NO_WAIT, &ev);
    if (hr == MF_E_NO_EVENTS_AVAILABLE)
        return false;
    if (FAILED(hr)) {
        *error = hrText("Encoder GetEvent", hr);
        return false;
    }
    MediaEventType type = MEUnknown;
    ev->GetType(&type);
    if (type == METransformNeedInput) {
        ++pendingNeedInput;
    } else if (type == METransformHaveOutput) {
        bool needMore = false;
        if (!drainOneOutput(out, error, &needMore))
            return false;
        if (gotOutput)
            *gotOutput = true;
    }
    return true;
}

bool H264Encoder::encode(const uint8_t *nv12, qint64 timestamp, bool forceKeyFrame, QList<Packet> &out,
                         QString *error)
{
    if (!d->transform) {
        *error = QStringLiteral("Encoder not open");
        return false;
    }
    const Config &c = d->config;
    const DWORD size = DWORD(c.width * c.height * 3 / 2);
    ComPtr<IMFSample> sample;
    HRESULT hr = makeSample(nv12, size, sample);
    if (FAILED(hr)) {
        *error = hrText("Creating input sample", hr);
        return false;
    }
    sample->SetSampleTime(timestamp);
    sample->SetSampleDuration(10'000'000 / c.fps);

    if (forceKeyFrame)
        setCodecUInt(d->codecApi.Get(), CODECAPI_AVEncVideoForceKeyFrame, 1);

    if (!d->async) {
        hr = d->transform->ProcessInput(d->inputId, sample.Get(), 0);
        if (hr == MF_E_NOTACCEPTING) {
            bool needMore = false;
            while (!needMore) {
                if (!d->drainOneOutput(out, error, &needMore))
                    return false;
            }
            hr = d->transform->ProcessInput(d->inputId, sample.Get(), 0);
        }
        if (FAILED(hr)) {
            *error = hrText("Encoder ProcessInput", hr);
            return false;
        }
        bool needMore = false;
        while (!needMore) {
            if (!d->drainOneOutput(out, error, &needMore))
                return false;
        }
        return true;
    }

    // Asynchronous MFT: collect queued events, wait for an input slot.
    error->clear();
    while (d->pumpEvent(false, out, error, nullptr)) {
    }
    if (!error->isEmpty())
        return false;
    while (d->pendingNeedInput == 0) {
        if (!d->pumpEvent(true, out, error, nullptr))
            return false;
    }
    hr = d->transform->ProcessInput(d->inputId, sample.Get(), 0);
    if (FAILED(hr)) {
        *error = hrText("Encoder ProcessInput", hr);
        return false;
    }
    --d->pendingNeedInput;
    // Wait until this frame is encoded or the encoder asks for more input.
    bool gotOutput = false;
    while (!gotOutput && d->pendingNeedInput == 0) {
        if (!d->pumpEvent(true, out, error, &gotOutput))
            return false;
    }
    return true;
}
