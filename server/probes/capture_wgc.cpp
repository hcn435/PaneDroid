#define NOMINMAX
#include <windows.h>
#include "../src/capture/pane_target.h"
#include <d3d11.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <string_view>
#include <vector>

using namespace winrt;
using namespace winrt::Windows::Graphics::Capture;
using namespace winrt::Windows::Graphics::DirectX;
using namespace winrt::Windows::Graphics::DirectX::Direct3D11;

namespace {
constexpr COLORREF firstColor = RGB(229, 31, 139);
constexpr COLORREF secondColor = RGB(24, 193, 191);
constexpr wchar_t markerClass[] = L"ExtDisplayPhase0CaptureMarker";

struct Monitor {
    HMONITOR handle;
    MONITORINFOEXW info;
};

BOOL CALLBACK readMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM context) {
    auto& monitors = *reinterpret_cast<std::vector<Monitor>*>(context);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info)) {
        monitors.push_back({monitor, info});
    }
    return TRUE;
}

LRESULT CALLBACK drawMarker(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message != WM_PAINT) {
        return DefWindowProcW(window, message, wParam, lParam);
    }
    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(window, &paint);
    RECT bounds{};
    GetClientRect(window, &bounds);
    const LONG middle = bounds.right / 2;
    RECT left{0, 0, middle, bounds.bottom};
    RECT right{middle, 0, bounds.right, bounds.bottom};
    HBRUSH first = CreateSolidBrush(firstColor);
    HBRUSH second = CreateSolidBrush(secondColor);
    FillRect(dc, &left, first);
    FillRect(dc, &right, second);
    DeleteObject(first);
    DeleteObject(second);
    EndPaint(window, &paint);
    return 0;
}

struct MarkerWindow {
    HWND handle{};
    ~MarkerWindow() { if (handle) DestroyWindow(handle); }
};

void showMarker(const Monitor& monitor, MarkerWindow& marker) {
    HINSTANCE module = GetModuleHandleW(nullptr);
    WNDCLASSW registration{};
    registration.lpfnWndProc = drawMarker;
    registration.hInstance = module;
    registration.lpszClassName = markerClass;
    if (!RegisterClassW(&registration)) {
        throw_last_error();
    }
    const auto& rect = monitor.info.rcMonitor;
    marker.handle = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        markerClass, L"Extended Display Phase 0 marker", WS_POPUP,
        rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top,
        nullptr, nullptr, module, nullptr);
    if (!marker.handle) {
        throw_last_error();
    }
    ShowWindow(marker.handle, SW_SHOWNOACTIVATE);
    UpdateWindow(marker.handle);
}

struct CapturedImage {
    UINT width;
    UINT height;
    std::vector<std::uint8_t> pixels;
};

CapturedImage copyFrame(ID3D11Device& graphics, ID3D11DeviceContext& context,
                        const Direct3D11CaptureFrame& frame) {
    auto access = frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
    com_ptr<ID3D11Texture2D> surface;
    check_hresult(access->GetInterface(__uuidof(ID3D11Texture2D), surface.put_void()));
    D3D11_TEXTURE2D_DESC desc{};
    surface->GetDesc(&desc);
    const auto size = frame.ContentSize();
    if (size.Width <= 0 || size.Height <= 0 || size.Width > 16384 || size.Height > 16384
            || static_cast<UINT>(size.Width) > desc.Width || static_cast<UINT>(size.Height) > desc.Height) {
        throw hresult_error(E_UNEXPECTED, L"Unexpected frame dimensions");
    }
    const auto width = static_cast<UINT>(size.Width);
    const auto height = static_cast<UINT>(size.Height);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.BindFlags = 0;
    desc.MiscFlags = 0;
    com_ptr<ID3D11Texture2D> staging;
    check_hresult(graphics.CreateTexture2D(&desc, nullptr, staging.put()));
    context.CopyResource(staging.get(), surface.get());
    const auto rowBytes = static_cast<size_t>(width) * 4;
    CapturedImage image{width, height, std::vector<std::uint8_t>(rowBytes * height)};
    D3D11_MAPPED_SUBRESOURCE mapped{};
    check_hresult(context.Map(staging.get(), 0, D3D11_MAP_READ, 0, &mapped));
    for (UINT row = 0; row < height; ++row) {
        std::memcpy(image.pixels.data() + rowBytes * row,
            static_cast<const std::uint8_t*>(mapped.pData) + static_cast<size_t>(mapped.RowPitch) * row, rowBytes);
    }
    context.Unmap(staging.get(), 0);
    return image;
}

bool hasMarker(const CapturedImage& image) {
    const auto matches = [&](UINT x, COLORREF color) {
        const auto* pixel = image.pixels.data() + (static_cast<size_t>(image.height / 2) * image.width + x) * 4;
        const std::array expected{GetBValue(color), GetGValue(color), GetRValue(color)};
        for (size_t index = 0; index < expected.size(); ++index) {
            if (std::abs(static_cast<int>(pixel[index]) - expected[index]) > 5) {
                return false;
            }
        }
        return true;
    };
    return matches(image.width / 4, firstColor) && matches(image.width * 3 / 4, secondColor);
}

void writeBmp(const CapturedImage& image, const wchar_t* path) {
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = static_cast<LONG>(image.width);
    info.biHeight = -static_cast<LONG>(image.height);
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biSizeImage = static_cast<DWORD>(image.pixels.size());
    BITMAPFILEHEADER header{};
    header.bfType = 0x4d42;
    header.bfOffBits = sizeof(header) + sizeof(info);
    header.bfSize = header.bfOffBits + info.biSizeImage;
    std::ofstream output(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    output.write(reinterpret_cast<const char*>(&header), sizeof(header));
    output.write(reinterpret_cast<const char*>(&info), sizeof(info));
    output.write(reinterpret_cast<const char*>(image.pixels.data()), image.pixels.size());
    output.close();
    if (!output) {
        throw hresult_error(E_FAIL, L"Writing BMP failed");
    }
}

CapturedImage captureMarker(const Monitor& monitor) {
    auto factory = get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    GraphicsCaptureItem item{nullptr};
    check_hresult(factory->CreateForMonitor(monitor.handle, guid_of<GraphicsCaptureItem>(), put_abi(item)));
    com_ptr<ID3D11Device> graphics;
    com_ptr<ID3D11DeviceContext> context;
    check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        nullptr, 0, D3D11_SDK_VERSION, graphics.put(), nullptr, context.put()));
    auto dxgiDevice = graphics.as<IDXGIDevice>();
    com_ptr<IInspectable> winrtDevice;
    check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgiDevice.get(), winrtDevice.put()));
    auto pool = Direct3D11CaptureFramePool::CreateFreeThreaded(winrtDevice.as<IDirect3DDevice>(),
        DirectXPixelFormat::B8G8R8A8UIntNormalized, 2, item.Size());
    auto session = pool.CreateCaptureSession(item);
    session.IsCursorCaptureEnabled(false);
    session.StartCapture();
    std::optional<CapturedImage> captured;
    const auto deadline = GetTickCount64() + 4000;
    while (GetTickCount64() < deadline) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            DispatchMessageW(&message);
        }
        if (auto frame = pool.TryGetNextFrame()) {
            auto image = copyFrame(*graphics, *context, frame);
            frame.Close();
            if (hasMarker(image)) {
                captured.emplace(std::move(image));
                break;
            }
        }
        Sleep(16);
    }
    session.Close();
    pool.Close();
    if (!captured) {
        throw hresult_error(E_FAIL, L"The requested monitor did not yield the test pattern");
    }
    return std::move(*captured);
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    const bool list = argc == 2 && std::wstring_view(argv[1]) == L"--list";
    if (!list && argc != 3) {
        std::wcerr << L"Usage: capture_wgc --list | NON_PRIMARY_DISPLAY OUTPUT.bmp\n";
        return 2;
    }
    try {
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        std::vector<Monitor> monitors;
        check_bool(EnumDisplayMonitors(nullptr, nullptr, readMonitor, reinterpret_cast<LPARAM>(&monitors)));
        for (const auto& monitor : monitors) {
            const auto& rect = monitor.info.rcMonitor;
            const bool primary = (monitor.info.dwFlags & MONITORINFOF_PRIMARY) != 0;
            std::wcout << monitor.info.szDevice << L" primary=" << primary << L" rect="
                << rect.left << L',' << rect.top << L',' << rect.right << L',' << rect.bottom << L" pane=" << (!primary && paneTarget(monitor.info.szDevice)) << L'\n';
            if (!list && !primary && std::wstring_view(argv[1]) == monitor.info.szDevice) {
                init_apartment(apartment_type::multi_threaded);
                if (!GraphicsCaptureSession::IsSupported()) {
                    throw hresult_error(E_NOTIMPL, L"Graphics Capture is unsupported");
                }
                MarkerWindow marker;
                showMarker(monitor, marker);
                auto image = captureMarker(monitor);
                writeBmp(image, argv[2]);
                std::wcout << L"PASS pattern=" << image.width << L'x' << image.height << L'\n';
                return 0;
            }
        }
        if (!list) {
            std::wcerr << L"Requested non-primary active monitor not found\n";
            return 3;
        }
        return 0;
    } catch (const hresult_error& failure) {
        std::wcerr << L"WGC: 0x" << std::hex << static_cast<std::uint32_t>(failure.code().value)
            << L" " << failure.message().c_str() << L'\n';
        return 1;
    } catch (const std::exception& failure) {
        std::cerr << failure.what() << '\n';
        return 1;
    }
}
