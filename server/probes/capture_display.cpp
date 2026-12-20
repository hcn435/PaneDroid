#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>

using Microsoft::WRL::ComPtr;

namespace {
struct Failure {
    const char* step;
    HRESULT code;
};

void check(HRESULT code, const char* step) {
    if (FAILED(code)) {
        throw Failure{step, code};
    }
}

void capture(IDXGIAdapter1* adapter, IDXGIOutput* output, const wchar_t* path) {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    check(D3D11CreateDevice(adapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                            nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context), "D3D11CreateDevice");
    ComPtr<IDXGIOutput1> output1;
    check(output->QueryInterface(IID_PPV_ARGS(&output1)), "Query IDXGIOutput1");
    ComPtr<IDXGIOutputDuplication> duplication;
    check(output1->DuplicateOutput(device.Get(), &duplication), "DuplicateOutput");

    DXGI_OUTDUPL_FRAME_INFO frameInfo{};
    ComPtr<IDXGIResource> resource;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
    do {
        const HRESULT acquire = duplication->AcquireNextFrame(500, &frameInfo, &resource);
        if (acquire == DXGI_ERROR_WAIT_TIMEOUT) {
            continue;
        }
        check(acquire, "AcquireNextFrame");
        if (frameInfo.LastPresentTime.QuadPart != 0) {
            break;
        }
        resource.Reset();
        check(duplication->ReleaseFrame(), "Release pointer update");
    } while (std::chrono::steady_clock::now() < deadline);
    if (!resource) {
        throw Failure{"Wait for desktop image", DXGI_ERROR_WAIT_TIMEOUT};
    }

    ComPtr<ID3D11Texture2D> image;
    check(resource.As(&image), "Query captured texture");
    D3D11_TEXTURE2D_DESC texture{};
    image->GetDesc(&texture);
    if (texture.Format != DXGI_FORMAT_B8G8R8A8_UNORM || texture.Width > 16384 || texture.Height > 16384) {
        throw Failure{"Unsupported capture texture", E_NOTIMPL};
    }
    texture.Usage = D3D11_USAGE_STAGING;
    texture.BindFlags = 0;
    texture.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    texture.MiscFlags = 0;
    ComPtr<ID3D11Texture2D> staging;
    check(device->CreateTexture2D(&texture, nullptr, &staging), "Create staging texture");
    context->CopyResource(staging.Get(), image.Get());
    check(duplication->ReleaseFrame(), "Release desktop frame");

    const UINT rowBytes = texture.Width * 4;
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = static_cast<LONG>(texture.Width);
    info.biHeight = -static_cast<LONG>(texture.Height);
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biCompression = BI_RGB;
    info.biSizeImage = rowBytes * texture.Height;
    BITMAPFILEHEADER file{};
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + info.biSizeImage;
    std::ofstream bitmap(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    if (!bitmap) {
        throw Failure{"Open output BMP", E_FAIL};
    }
    bitmap.write(reinterpret_cast<const char*>(&file), sizeof(file));
    bitmap.write(reinterpret_cast<const char*>(&info), sizeof(info));
    D3D11_MAPPED_SUBRESOURCE mapped{};
    check(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Read staging texture");
    const auto* pixels = static_cast<const char*>(mapped.pData);
    for (UINT row = 0; row < texture.Height; ++row) {
        bitmap.write(pixels + static_cast<size_t>(row) * mapped.RowPitch, rowBytes);
    }
    context->Unmap(staging.Get(), 0);
    bitmap.close();
    if (!bitmap) {
        throw Failure{"Write output BMP", E_FAIL};
    }
    std::wcout << L"Captured " << texture.Width << L'x' << texture.Height << L" to " << path << L'\n';
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    const bool list = argc == 2 && std::wstring_view(argv[1]) == L"--list";
    if (!list && argc != 3) {
        std::wcerr << L"Usage: capture_display --list | DISPLAY_DEVICE OUTPUT.bmp\n";
        return 2;
    }
    try {
        ComPtr<IDXGIFactory1> factory;
        check(CreateDXGIFactory1(IID_PPV_ARGS(&factory)), "CreateDXGIFactory1");
        for (UINT index = 0;; ++index) {
            ComPtr<IDXGIAdapter1> adapter;
            const HRESULT adapterResult = factory->EnumAdapters1(index, &adapter);
            if (adapterResult == DXGI_ERROR_NOT_FOUND) {
                break;
            }
            check(adapterResult, "EnumAdapters1");
            DXGI_ADAPTER_DESC1 adapterDesc{};
            check(adapter->GetDesc1(&adapterDesc), "Get adapter description");
            std::wcout << adapterDesc.Description << L" LUID=" << std::hex
                       << static_cast<UINT>(adapterDesc.AdapterLuid.HighPart) << L':'
                       << adapterDesc.AdapterLuid.LowPart << std::dec << L'\n';
            for (UINT outputIndex = 0;; ++outputIndex) {
                ComPtr<IDXGIOutput> output;
                const HRESULT outputResult = adapter->EnumOutputs(outputIndex, &output);
                if (outputResult == DXGI_ERROR_NOT_FOUND) {
                    break;
                }
                check(outputResult, "EnumOutputs");
                DXGI_OUTPUT_DESC desc{};
                check(output->GetDesc(&desc), "Get output description");
                const auto bounds = desc.DesktopCoordinates;
                std::wcout << L"  " << desc.DeviceName << L" attached=" << desc.AttachedToDesktop
                           << L" rect=" << bounds.left << L',' << bounds.top << L','
                           << bounds.right << L',' << bounds.bottom << L'\n';
                if (!list && desc.AttachedToDesktop && std::wstring_view(argv[1]) == desc.DeviceName) {
                    capture(adapter.Get(), output.Get(), argv[2]);
                    return 0;
                }
            }
        }
        if (!list) {
            std::wcerr << L"Requested attached DXGI output was not found\n";
            return 3;
        }
        return 0;
    } catch (const Failure& failure) {
        std::cerr << failure.step << ": 0x" << std::hex << failure.code << '\n';
        return 1;
    }
}
