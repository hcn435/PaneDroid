#define NOMINMAX
#include <windows.h>

#include <iostream>
#include <string_view>

namespace {
constexpr wchar_t className[] = L"ExtDisplayPhase1Marker";
struct Target {
    std::wstring_view expectedName;
    RECT area{};
    bool found = false;
};

BOOL CALLBACK findMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM parameter) {
    auto& target = *reinterpret_cast<Target*>(parameter);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info) && !(info.dwFlags & MONITORINFOF_PRIMARY)
            && info.szDevice == target.expectedName) {
        target.area = info.rcMonitor;
        target.found = true;
        return FALSE;
    }
    return TRUE;
}

LRESULT CALLBACK draw(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_TIMER) {
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    if (message == WM_PAINT) {
        const auto step = (GetTickCount64() / 250) % 4;
        constexpr COLORREF colors[] = {RGB(229,31,139), RGB(24,193,191), RGB(245,223,56), RGB(55,80,228)};
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        RECT area{};
        GetClientRect(window, &area);
        HBRUSH brush = CreateSolidBrush(colors[step]);
        FillRect(dc, &area, brush);
        DeleteObject(brush);
        EndPaint(window, &paint);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc != 2) return 2;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Target target{argv[1]};
    EnumDisplayMonitors(nullptr, nullptr, findMonitor, reinterpret_cast<LPARAM>(&target));
    if (!target.found) {
        std::wcerr << L"No matching secondary monitor\n";
        return 3;
    }
    const auto module = GetModuleHandleW(nullptr);
    WNDCLASSW type{};
    type.hInstance = module;
    type.lpfnWndProc = draw;
    type.lpszClassName = className;
    if (!RegisterClassW(&type)) return 1;
    const auto& area = target.area;
    HWND window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE, className, L"ExtDisplay test marker",
        WS_POPUP, area.left, area.top, area.right - area.left, area.bottom - area.top, nullptr, nullptr, module, nullptr);
    if (!window) return 1;
    ShowWindow(window, SW_SHOWNOACTIVATE);
    UpdateWindow(window);
    bool timer = SetTimer(window, 1, 100, nullptr) != 0;
    const auto until = GetTickCount64() + 9000;
    while (timer && GetTickCount64() < until) {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&message);
        Sleep(10);
    }
    DestroyWindow(window);
    return timer ? 0 : 1;
}
