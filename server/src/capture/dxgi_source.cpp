#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include "bgra_nv12.h"
#include "dxgi_source.h"

#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace extdisplay {
namespace {
void check(HRESULT result, const char* operation) {
    if (FAILED(result)) {
        std::ostringstream error;
        error << operation << ": 0x" << std::hex << result;
        throw std::runtime_error(error.str());
    }
}

struct FrameLease {
    IDXGIOutputDuplication& duplication;
    ~FrameLease() { duplication.ReleaseFrame(); }
};

struct TextureMap {
    ID3D11DeviceContext& context;
    ID3D11Texture2D& texture;
    ~TextureMap() { context.Unmap(&texture, 0); }
};
} // namespace

struct DxgiSource::Impl {
    // Output is the requested stream size; captureWidth/captureHeight are the native desktop size.
    unsigned width;
    unsigned height;
    unsigned captureWidth = 0;
    unsigned captureHeight = 0;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGIOutputDuplication> duplication;
    ComPtr<ID3D11Texture2D> staging;
    std::vector<std::uint8_t> lastFrame;
    unsigned captures = 0;
    unsigned changes = 0;
    std::uint64_t previousFingerprint = 0;

    Impl(std::wstring_view name, unsigned frameWidth, unsigned frameHeight)
        : width(frameWidth), height(frameHeight), lastFrame(static_cast<std::size_t>(width) * height * 3 / 2) {
        ComPtr<IDXGIFactory1> factory;
        check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "Create DXGI factory");
        for (UINT adapterIndex = 0;; ++adapterIndex) {
            ComPtr<IDXGIAdapter1> adapter;
            const HRESULT adapterResult = factory->EnumAdapters1(adapterIndex, &adapter);
            if (adapterResult == DXGI_ERROR_NOT_FOUND) break;
            check(adapterResult, "Enumerate adapter");
            for (UINT outputIndex = 0;; ++outputIndex) {
                ComPtr<IDXGIOutput> output;
                const HRESULT outputResult = adapter->EnumOutputs(outputIndex, &output);
                if (outputResult == DXGI_ERROR_NOT_FOUND) break;
                check(outputResult, "Enumerate output");
                DXGI_OUTPUT_DESC outputDesc{};
                check(output->GetDesc(&outputDesc), "Get output identity");
                if (!outputDesc.AttachedToDesktop || name != outputDesc.DeviceName) continue;
                MONITORINFO monitorInfo{};
                monitorInfo.cbSize = sizeof(monitorInfo);
                if (!GetMonitorInfoW(outputDesc.Monitor, &monitorInfo) || (monitorInfo.dwFlags & MONITORINFOF_PRIMARY)) {
                    throw std::invalid_argument("The selected output must be an independent secondary monitor");
                }
                if (outputDesc.Rotation != DXGI_MODE_ROTATION_IDENTITY
                        && outputDesc.Rotation != DXGI_MODE_ROTATION_UNSPECIFIED) {
                    throw std::invalid_argument("The probe requires an unrotated output");
                }
                check(D3D11CreateDevice(adapter.Get(), D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                    nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context), "Create D3D11 capture device");
                ComPtr<IDXGIOutput1> duplicateSource;
                check(output.As(&duplicateSource), "Query DXGI output duplication interface");
                check(duplicateSource->DuplicateOutput(device.Get(), &duplication), "Duplicate selected output");
                return;
            }
        }
        throw std::invalid_argument("No attached DXGI output matched the selected display name");
    }

    bool update(unsigned timeoutMs) {
        DXGI_OUTDUPL_FRAME_INFO info{};
        ComPtr<IDXGIResource> resource;
        const HRESULT result = duplication->AcquireNextFrame(timeoutMs, &info, &resource);
        if (result == DXGI_ERROR_WAIT_TIMEOUT) return false;
        check(result, "Acquire selected desktop frame");
        FrameLease release{*duplication.Get()};
        if (info.LastPresentTime.QuadPart == 0 && captures > 0) return false;
        if (info.ProtectedContentMaskedOut) throw std::runtime_error("Capture contains masked protected content");

        ComPtr<ID3D11Texture2D> image;
        check(resource.As(&image), "Query captured texture");
        D3D11_TEXTURE2D_DESC description{};
        image->GetDesc(&description);
        if (description.Format != DXGI_FORMAT_B8G8R8A8_UNORM || description.Width > 16384 || description.Height > 16384) {
            throw std::runtime_error("Unsupported capture texture format or size");
        }
        if (captureWidth != 0 && (description.Width != captureWidth || description.Height != captureHeight)) {
            throw std::runtime_error("Capture dimensions changed; reopen the source");
        }
        captureWidth = description.Width;
        captureHeight = description.Height;
        if (!staging) {
            description.Usage = D3D11_USAGE_STAGING;
            description.BindFlags = 0;
            description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            description.MiscFlags = 0;
            check(device->CreateTexture2D(&description, nullptr, &staging), "Allocate capture staging texture");
        }
        context->CopyResource(staging.Get(), image.Get());
        D3D11_MAPPED_SUBRESOURCE map{};
        check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &map), "Map BGRA capture frame");
        TextureMap unmap{*context.Get(), *staging.Get()};
        bgraToNv12(static_cast<const std::uint8_t*>(map.pData), static_cast<std::size_t>(map.RowPitch) * captureHeight,
            map.RowPitch, captureWidth, captureHeight, width, height, lastFrame.data(), lastFrame.size());
        // Sample the luma plane to distinguish the synthetic window color changes during acceptance.
        std::uint64_t fingerprint = 0;
        for (std::size_t pixel = 0; pixel < static_cast<std::size_t>(width) * height; pixel += 997) {
            fingerprint = (fingerprint * 131) + lastFrame[pixel];
        }
        if (captures++ == 0 || fingerprint != previousFingerprint) ++changes;
        previousFingerprint = fingerprint;
        return true;
    }
};

DxgiSource::DxgiSource(std::wstring_view displayName, unsigned width, unsigned height) {
    if (width == 0 || height == 0 || width > 1920 || height > 1080 || width % 2 || height % 2) {
        throw std::invalid_argument("Invalid capture dimensions");
    }
    impl_ = std::make_unique<Impl>(displayName, width, height);
}

DxgiSource::~DxgiSource() = default;

bool DxgiSource::writeNv12(std::uint8_t* destination, std::size_t bytes) {
    if (!destination || bytes != impl_->lastFrame.size()) throw std::invalid_argument("Incorrect NV12 destination size");
    bool fresh = false;
    if (impl_->captures) {
        fresh = impl_->update(0);
    } else if (!impl_->update(2000)) {
        throw std::runtime_error("No desktop frame acquired");
    } else {
        fresh = true;
    }
    std::copy(impl_->lastFrame.begin(), impl_->lastFrame.end(), destination);
    return fresh;
}

unsigned DxgiSource::capturedFrames() const { return impl_->captures; }
unsigned DxgiSource::changedFrames() const { return impl_->changes; }
} // namespace extdisplay
