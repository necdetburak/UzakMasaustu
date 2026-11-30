#include "ScreenCapturer.h"

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <algorithm>
#include <cstring>

using Microsoft::WRL::ComPtr;

namespace {
QString hrText(const char *what, HRESULT hr)
{
    return QStringLiteral("%1 failed (0x%2)").arg(QLatin1StringView(what)).arg(quint32(hr), 8, 16, QLatin1Char('0'));
}
} // namespace

struct ScreenCapturer::Private {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutputDuplication> duplication;
    ComPtr<ID3D11Texture2D> staging;
    int width = 0;
    int height = 0;
    QRect desktop;
    int monitorIndex = 0;
    bool frameHeld = false;
};

ScreenCapturer::ScreenCapturer()
    : d(std::make_unique<Private>())
{
}

ScreenCapturer::~ScreenCapturer()
{
    close();
}

bool ScreenCapturer::isOpen() const
{
    return d->duplication != nullptr;
}

int ScreenCapturer::width() const { return d->width; }
int ScreenCapturer::height() const { return d->height; }
QRect ScreenCapturer::desktopRect() const { return d->desktop; }

void ScreenCapturer::close()
{
    if (d->duplication && d->frameHeld)
        d->duplication->ReleaseFrame();
    d->frameHeld = false;
    d->staging.Reset();
    d->duplication.Reset();
    d->context.Reset();
    d->device.Reset();
}

namespace {
struct OutputRef {
    ComPtr<IDXGIAdapter1> adapter;
    ComPtr<IDXGIOutput> output;
    ScreenCapturer::Monitor info;
};

// All desktop-attached monitors across all adapters, primary first, then
// left-to-right / top-to-bottom so indices are stable and intuitive.
std::vector<OutputRef> enumerateOutputs()
{
    std::vector<OutputRef> list;
    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
        return list;
    ComPtr<IDXGIAdapter1> adapter;
    for (UINT a = 0; factory->EnumAdapters1(a, &adapter) != DXGI_ERROR_NOT_FOUND; ++a) {
        ComPtr<IDXGIOutput> o;
        for (UINT i = 0; adapter->EnumOutputs(i, &o) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_OUTPUT_DESC desc;
            o->GetDesc(&desc);
            if (!desc.AttachedToDesktop)
                continue;
            const RECT &r = desc.DesktopCoordinates;
            OutputRef ref;
            ref.adapter = adapter;
            ref.output = o;
            ref.info.rect = QRect(r.left, r.top, r.right - r.left, r.bottom - r.top);
            ref.info.primary = r.left == 0 && r.top == 0;
            ref.info.deviceName = QString::fromWCharArray(desc.DeviceName);
            list.push_back(ref);
        }
    }
    std::stable_sort(list.begin(), list.end(), [](const OutputRef &a, const OutputRef &b) {
        if (a.info.primary != b.info.primary)
            return a.info.primary;
        if (a.info.rect.x() != b.info.rect.x())
            return a.info.rect.x() < b.info.rect.x();
        return a.info.rect.y() < b.info.rect.y();
    });
    return list;
}
} // namespace

QList<ScreenCapturer::Monitor> ScreenCapturer::monitors()
{
    QList<Monitor> out;
    for (const OutputRef &r : enumerateOutputs())
        out << r.info;
    return out;
}

int ScreenCapturer::monitorIndex() const
{
    return d->monitorIndex;
}

bool ScreenCapturer::open(int monitorIndex, QString *error)
{
    close();

    // Follow the current input desktop (e.g. after a lock screen switch).
    if (HDESK desk = OpenInputDesktop(0, FALSE, GENERIC_ALL)) {
        SetThreadDesktop(desk);
        CloseDesktop(desk);
    }

    const std::vector<OutputRef> outputs = enumerateOutputs();
    if (outputs.empty()) {
        *error = QStringLiteral("No display output found.");
        return false;
    }
    if (monitorIndex < 0 || monitorIndex >= int(outputs.size()))
        monitorIndex = 0; // primary
    d->monitorIndex = monitorIndex;
    ComPtr<IDXGIAdapter1> adapter = outputs[size_t(monitorIndex)].adapter;
    ComPtr<IDXGIOutput> output = outputs[size_t(monitorIndex)].output;

    HRESULT hr = S_OK;
    ComPtr<IDXGIOutput1> output1;
    if (!output || FAILED(hr = output.As(&output1))) {
        *error = output ? hrText("IDXGIOutput1", hr) : QStringLiteral("No display output found.");
        close();
        return false;
    }

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    hr = D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                           UINT(std::size(levels)), D3D11_SDK_VERSION, &d->device, nullptr, &d->context);
    if (FAILED(hr)) {
        *error = hrText("D3D11CreateDevice", hr);
        close();
        return false;
    }

    hr = output1->DuplicateOutput(d->device.Get(), &d->duplication);
    if (FAILED(hr)) {
        *error = hrText("DuplicateOutput", hr);
        close();
        return false;
    }

    DXGI_OUTPUT_DESC desc;
    output->GetDesc(&desc);
    const RECT &r = desc.DesktopCoordinates;
    d->desktop = QRect(r.left, r.top, r.right - r.left, r.bottom - r.top);

    DXGI_OUTDUPL_DESC dupDesc;
    d->duplication->GetDesc(&dupDesc);
    d->width = int(dupDesc.ModeDesc.Width) & ~1;
    d->height = int(dupDesc.ModeDesc.Height) & ~1;

    D3D11_TEXTURE2D_DESC td{};
    td.Width = dupDesc.ModeDesc.Width;
    td.Height = dupDesc.ModeDesc.Height;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_STAGING;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    hr = d->device->CreateTexture2D(&td, nullptr, &d->staging);
    if (FAILED(hr)) {
        *error = hrText("CreateTexture2D", hr);
        close();
        return false;
    }
    return true;
}

ScreenCapturer::Result ScreenCapturer::acquire(int timeoutMs, std::vector<uint8_t> &bgra, QString *error)
{
    if (!d->duplication)
        return Result::Lost;

    if (d->frameHeld) {
        d->duplication->ReleaseFrame();
        d->frameHeld = false;
    }

    DXGI_OUTDUPL_FRAME_INFO info{};
    ComPtr<IDXGIResource> resource;
    HRESULT hr = d->duplication->AcquireNextFrame(UINT(timeoutMs), &info, &resource);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT)
        return Result::NoChange;
    if (hr == DXGI_ERROR_ACCESS_LOST || hr == DXGI_ERROR_INVALID_CALL)
        return Result::Lost;
    if (FAILED(hr)) {
        *error = hrText("AcquireNextFrame", hr);
        return Result::Error;
    }
    d->frameHeld = true;

    // Pointer-only updates carry no new image.
    if (info.LastPresentTime.QuadPart == 0)
        return Result::NoChange;

    ComPtr<ID3D11Texture2D> texture;
    hr = resource.As(&texture);
    if (FAILED(hr)) {
        *error = hrText("Desktop texture", hr);
        return Result::Error;
    }
    D3D11_TEXTURE2D_DESC desc;
    texture->GetDesc(&desc);
    if (desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM) {
        *error = QStringLiteral("Unsupported desktop format %1 (HDR displays are not supported yet).")
                     .arg(int(desc.Format));
        return Result::Error;
    }
    if (int(desc.Width & ~1u) != d->width || int(desc.Height & ~1u) != d->height)
        return Result::Lost; // mode change; reopen

    d->context->CopyResource(d->staging.Get(), texture.Get());
    d->duplication->ReleaseFrame();
    d->frameHeld = false;

    D3D11_MAPPED_SUBRESOURCE mapped;
    hr = d->context->Map(d->staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr)) {
        *error = hrText("Map", hr);
        return Result::Error;
    }
    const size_t rowBytes = size_t(d->width) * 4;
    bgra.resize(rowBytes * size_t(d->height));
    const auto *src = static_cast<const uint8_t *>(mapped.pData);
    for (int y = 0; y < d->height; ++y)
        std::memcpy(bgra.data() + rowBytes * size_t(y), src + size_t(mapped.RowPitch) * size_t(y), rowBytes);
    d->context->Unmap(d->staging.Get(), 0);
    return Result::NewFrame;
}
