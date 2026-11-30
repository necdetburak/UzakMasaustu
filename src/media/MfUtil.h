#pragma once

// Small helpers shared by the Media Foundation encoder/decoder.
// Include only from .cpp files.

#include <QByteArray>
#include <QString>

#include <windows.h>
#include <mfapi.h>
#include <mferror.h>
#include <mfidl.h>
#include <mftransform.h>
#include <strmif.h>
#include <codecapi.h>
#include <wrl/client.h>

#include <cstring>

#if defined(__MINGW32__)
// MinGW's strmif.h lacks the __uuidof() binding ComPtr needs for ICodecAPI.
__CRT_UUID_DECL(ICodecAPI, 0x901db4c7, 0x31ce, 0x41a2, 0x85, 0xdc, 0x8f, 0xa0, 0xbf, 0x41, 0xb8, 0xda)
#endif

namespace mf {

using Microsoft::WRL::ComPtr;

inline QString hrText(const char *what, HRESULT hr)
{
    return QStringLiteral("%1 failed (0x%2)").arg(QLatin1StringView(what)).arg(quint32(hr), 8, 16, QLatin1Char('0'));
}

inline HRESULT makeSample(const void *data, DWORD size, ComPtr<IMFSample> &sample)
{
    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = MFCreateMemoryBuffer(size, &buffer);
    if (FAILED(hr))
        return hr;
    BYTE *dst = nullptr;
    hr = buffer->Lock(&dst, nullptr, nullptr);
    if (FAILED(hr))
        return hr;
    std::memcpy(dst, data, size);
    buffer->Unlock();
    buffer->SetCurrentLength(size);
    hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr))
        hr = sample->AddBuffer(buffer.Get());
    return hr;
}

inline HRESULT makeEmptySample(DWORD size, ComPtr<IMFSample> &sample)
{
    ComPtr<IMFMediaBuffer> buffer;
    HRESULT hr = MFCreateMemoryBuffer(size, &buffer);
    if (SUCCEEDED(hr))
        hr = MFCreateSample(&sample);
    if (SUCCEEDED(hr))
        hr = sample->AddBuffer(buffer.Get());
    return hr;
}

inline QByteArray sampleBytes(IMFSample *sample)
{
    ComPtr<IMFMediaBuffer> buffer;
    if (FAILED(sample->ConvertToContiguousBuffer(&buffer)))
        return {};
    BYTE *p = nullptr;
    DWORD len = 0;
    if (FAILED(buffer->Lock(&p, nullptr, &len)))
        return {};
    QByteArray out(reinterpret_cast<const char *>(p), int(len));
    buffer->Unlock();
    return out;
}

inline void setCodecUInt(ICodecAPI *api, const GUID &key, ULONG value)
{
    if (!api)
        return;
    VARIANT v;
    v.vt = VT_UI4;
    v.ulVal = value;
    api->SetValue(&key, &v);
}

inline void setCodecBool(ICodecAPI *api, const GUID &key, bool value)
{
    if (!api)
        return;
    VARIANT v;
    v.vt = VT_BOOL;
    v.boolVal = value ? VARIANT_TRUE : VARIANT_FALSE;
    api->SetValue(&key, &v);
}

inline QString friendlyName(IMFActivate *activate)
{
    WCHAR *name = nullptr;
    UINT32 len = 0;
    if (FAILED(activate->GetAllocatedString(MFT_FRIENDLY_NAME_Attribute, &name, &len)))
        return QStringLiteral("H.264 MFT");
    const QString s = QString::fromWCharArray(name, int(len));
    CoTaskMemFree(name);
    return s;
}

// Returns the NAL unit types present in an Annex-B buffer.
template<typename F>
void forEachNal(const QByteArray &data, F &&fn)
{
    const auto *p = reinterpret_cast<const uint8_t *>(data.constData());
    const qsizetype n = data.size();
    for (qsizetype i = 0; i + 3 < n; ++i) {
        if (p[i] == 0 && p[i + 1] == 0 && p[i + 2] == 1) {
            fn(p[i + 3] & 0x1F);
            i += 2;
        }
    }
}

} // namespace mf
