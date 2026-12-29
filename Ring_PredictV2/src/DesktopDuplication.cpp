#include "DesktopDuplication.h"

#ifdef Q_OS_WIN

#include <algorithm>
#include <cwchar>
#include <vector>

#include <QElapsedTimer>

#include <qt_windows.h>   // windows.h without its min and max macros
#include <d3d11.h>
#include <dxgi1_5.h>
#include <wrl/client.h>

#include "ScreenGrab.h"

namespace rp {

using Microsoft::WRL::ComPtr;

namespace {

const qint64 kMoment = 100;                        // milliseconds

// How much light the white of ordinary programs is on an HDR monitor, in the measure its frames come in. 0 when
// Windows does not say.
double ordinaryWhite(const WCHAR* monitor) {
    UINT32 paths = 0, modes = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes) != ERROR_SUCCESS) return 0;
    std::vector<DISPLAYCONFIG_PATH_INFO> path(paths);
    std::vector<DISPLAYCONFIG_MODE_INFO> mode(modes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, path.data(), &modes, mode.data(), nullptr) != ERROR_SUCCESS) return 0;
    for (UINT32 i = 0; i < paths; i++) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME name{};
        name.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
        name.header.size = sizeof(name);
        name.header.adapterId = path[i].sourceInfo.adapterId;
        name.header.id = path[i].sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&name.header) != ERROR_SUCCESS || std::wcscmp(name.viewGdiDeviceName, monitor) != 0) continue;
        DISPLAYCONFIG_SDR_WHITE_LEVEL level{};
        level.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL;
        level.header.size = sizeof(level);
        level.header.adapterId = path[i].targetInfo.adapterId;
        level.header.id = path[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&level.header) == ERROR_SUCCESS) return level.SDRWhiteLevel / 1000.0;
    }
    return 0;
}

// What a texture of the graphics card shows
QImage download(ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* texture, const WCHAR* monitor) {
    D3D11_TEXTURE2D_DESC d{};
    texture->GetDesc(&d);
    d.MipLevels = d.ArraySize = 1;
    d.SampleDesc = {1, 0};
    d.Usage = D3D11_USAGE_STAGING;
    d.BindFlags = d.MiscFlags = 0;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> copy;
    if (FAILED(device->CreateTexture2D(&d, nullptr, copy.GetAddressOf()))) return {};
    context->CopyResource(copy.Get(), texture);
    D3D11_MAPPED_SUBRESOURCE memory{};
    if (FAILED(context->Map(copy.Get(), 0, D3D11_MAP_READ, 0, &memory))) return {};
    const auto as = [&](QImage::Format format) {
        const QImage there(static_cast<const uchar*>(memory.pData), int(d.Width), int(d.Height), qsizetype(memory.RowPitch), format);
        return there.convertToFormat(QImage::Format_RGB32);
    };
    QImage out;
    switch (d.Format) {
    case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: case DXGI_FORMAT_B8G8R8X8_UNORM: out = as(QImage::Format_ARGB32); break;
    case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: out = as(QImage::Format_RGBA8888); break;
    case DXGI_FORMAT_R10G10B10A2_UNORM: out = as(QImage::Format_BGR30); break;
    case DXGI_FORMAT_R16G16B16A16_FLOAT:
        out = fromLight(static_cast<const qfloat16*>(memory.pData), QSize(int(d.Width), int(d.Height)), qsizetype(memory.RowPitch), ordinaryWhite(monitor));
        break;
    default: break;
    }
    context->Unmap(copy.Get(), 0);
    return out;
}

} // namespace

struct DesktopDuplication::Monitor {
    ComPtr<ID3D11Device> device;                   // the graphics card this monitor is plugged into
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutput1> output;
    DXGI_OUTPUT_DESC place{};
    ComPtr<IDXGIOutputDuplication> duplication;
    bool drawn = false;                            // the picture is of a frame that something was drawn in
    bool opened = false;
    QImage picture;
    HRESULT trouble = S_OK;

    void close() {
        drawn = false;
        picture = QImage();
        duplication.Reset();
    }

    bool open() {
        if (duplication) return true;
        ComPtr<IDXGIOutput5> newer;                // hands over the frames of an HDR monitor as they are
        if (SUCCEEDED(output.As(&newer))) {
            const DXGI_FORMAT formats[] = {DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_B8G8R8A8_UNORM};
            trouble = newer->DuplicateOutput1(device.Get(), 0, ARRAYSIZE(formats), formats, duplication.GetAddressOf());
            if (SUCCEEDED(trouble)) return true;
        }
        trouble = output->DuplicateOutput(device.Get(), duplication.ReleaseAndGetAddressOf());
        return SUCCEEDED(trouble);
    }

    // Asks for the next frame. True when there is nothing more to wait for.
    bool next(UINT milliseconds) {
        DXGI_OUTDUPL_FRAME_INFO info{};
        ComPtr<IDXGIResource> resource;
        trouble = duplication->AcquireNextFrame(milliseconds, &info, resource.GetAddressOf());
        if (trouble == DXGI_ERROR_WAIT_TIMEOUT) return false;
        if (FAILED(trouble)) {
            const bool again = trouble == DXGI_ERROR_ACCESS_LOST && !opened;    // the game has just changed how it fills the screen
            opened = true;
            close();
            return !(again && open());
        }
        const bool fresh = info.LastPresentTime.QuadPart != 0;      // 0: only the mouse has moved, or nothing has been shown yet
        if (fresh || picture.isNull()) {
            ComPtr<ID3D11Texture2D> texture;
            if (SUCCEEDED(resource.As(&texture))) picture = download(device.Get(), context.Get(), texture.Get(), place.DeviceName);
        }
        // Given back at once: while a frame is held, Windows only notes down what changes and does not draw it into the
        // next one. Held until the next picture was wanted, it made that picture an old one.
        duplication->ReleaseFrame();
        drawn = drawn || (fresh && !picture.isNull());
        return fresh && !picture.isNull();
    }
};

DesktopDuplication::DesktopDuplication() {
    ComPtr<IDXGIFactory1> factory;
    HRESULT result = CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()));
    ComPtr<IDXGIAdapter1> card;
    for (UINT i = 0; SUCCEEDED(result) && SUCCEEDED(factory->EnumAdapters1(i, card.ReleaseAndGetAddressOf())); i++) {
        ComPtr<ID3D11Device> device;               // made for a card that has a monitor
        ComPtr<ID3D11DeviceContext> context;
        ComPtr<IDXGIOutput> output;
        for (UINT j = 0; SUCCEEDED(card->EnumOutputs(j, output.ReleaseAndGetAddressOf())); j++) {
            auto monitor = std::make_unique<Monitor>();
            if (FAILED(output->GetDesc(&monitor->place)) || !monitor->place.AttachedToDesktop) continue;
            if (!device) monitor->trouble = D3D11CreateDevice(card.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, device.GetAddressOf(), nullptr, context.GetAddressOf());
            if (SUCCEEDED(monitor->trouble)) monitor->trouble = output.As(&monitor->output);
            if (SUCCEEDED(monitor->trouble)) {
                monitor->device = device;
                monitor->context = context;
            }
            monitors_.push_back(std::move(monitor));
        }
    }
}

DesktopDuplication::~DesktopDuplication() = default;

QList<DesktopDuplication::Frame> DesktopDuplication::frames(int patience) {
    QElapsedTimer since;
    since.start();
    std::vector<Monitor*> waiting;
    for (const auto& monitor : monitors_) {
        monitor->opened = false;
        if (monitor->device && monitor->open()) waiting.push_back(monitor.get());
    }
    const size_t all = waiting.size();
    qint64 until = patience;
    while (!waiting.empty()) {
        const UINT turn = waiting.size() > 1 ? 8 : 16;
        waiting.erase(std::remove_if(waiting.begin(), waiting.end(), [&](Monitor* monitor) {
            if (monitor->next(turn)) return true;
            // From a monitor that has given a picture before, no frame for a moment means that it still shows the same
            return since.elapsed() >= (monitor->drawn ? std::min(until, kMoment) : until);
        }), waiting.end());
        // One monitor shows the game. On the others nothing may be moving, and they must not hold up the answer:
        // from the first frame on they have a moment more.
        if (waiting.size() < all) until = std::min(until, since.elapsed() + kMoment);
    }
    QList<Frame> out;
    trouble_.clear();
    for (const auto& monitor : monitors_) {
        const int quarters = monitor->place.Rotation >= DXGI_MODE_ROTATION_ROTATE90 ? int(monitor->place.Rotation) - int(DXGI_MODE_ROTATION_IDENTITY) : 0;
        if (!monitor->picture.isNull()) out << Frame{QPoint(monitor->place.DesktopCoordinates.left, monitor->place.DesktopCoordinates.top), turned(monitor->picture, quarters)};
        else trouble_ << QStringLiteral("%1 gave no frame (0x%2).").arg(QString::fromWCharArray(monitor->place.DeviceName)).arg(quint32(monitor->trouble), 8, 16, QLatin1Char('0'));
    }
    if (monitors_.empty()) trouble_ << QStringLiteral("No graphics card has a monitor.");
    return out;
}

} // namespace rp

#else

namespace rp {

struct DesktopDuplication::Monitor {};
DesktopDuplication::DesktopDuplication() = default;
DesktopDuplication::~DesktopDuplication() = default;
QList<DesktopDuplication::Frame> DesktopDuplication::frames(int) { return {}; }

} // namespace rp

#endif

namespace rp {

QString DesktopDuplication::trouble() const { return trouble_.join(QLatin1Char(' ')); }

} // namespace rp
