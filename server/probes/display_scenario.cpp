#define NOMINMAX
#include <windows.h>

#include <cmath>
#include <iostream>
#include <string>
#include <string_view>
#include <utility>

// Drives a scrollable, draggable and animated window on the extended display so the streaming
// pipeline sees the same kinds of content changes a real document, spreadsheet or video would
// produce. It only draws on the chosen monitor and exits after the requested duration.
namespace {
constexpr wchar_t className[] = L"ExtDisplayScenario";

struct Scenario {
    RECT area{};
    bool found = false;
};

BOOL CALLBACK matchMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM parameter) {
    auto* pair = reinterpret_cast<std::pair<Scenario*, const wchar_t*>*>(parameter);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (GetMonitorInfoW(monitor, &info) && !(info.dwFlags & MONITORINFOF_PRIMARY)
            && std::wstring_view(info.szDevice) == pair->second) {
        pair->first->area = info.rcMonitor;
        pair->first->found = true;
        return FALSE;
    }
    return TRUE;
}

ULONGLONG startedAt = 0;

LRESULT CALLBACK draw(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_TIMER) {
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    if (message != WM_PAINT) return DefWindowProcW(window, message, wParam, lParam);

    PAINTSTRUCT paint{};
    HDC dc = BeginPaint(window, &paint);
    RECT client{};
    GetClientRect(window, &client);
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    const auto elapsed = GetTickCount64() - startedAt;

    // Phase 1 (0-40%): vertical scroll of dense text lines.
    // Phase 2 (40-70%): horizontal window drag across the monitor.
    // Phase 3 (70-100%): animated video-like blocks.
    const auto phase = static_cast<int>((elapsed / 100) % 100);

    if (phase < 40) {
        HBRUSH background = CreateSolidBrush(RGB(250, 250, 250));
        FillRect(dc, &client, background);
        DeleteObject(background);
        const auto scroll = static_cast<int>((elapsed / 4) % 60);
        SetBkMode(dc, TRANSPARENT);
        for (int line = -2; line < 60; ++line) {
            const auto y = (line + scroll) * 24;
            if (y < -24 || y > height) continue;
            const auto shade = 40 + ((line * 37) % 180);
            SetTextColor(dc, RGB(shade, shade, shade));
            const auto text = L"The quick brown fox jumps over the lazy dog 0123456789 " + std::to_wstring(line);
            TextOutW(dc, 16, y, text.c_str(), static_cast<int>(text.size()));
        }
    } else if (phase < 70) {
        HBRUSH background = CreateSolidBrush(RGB(20, 30, 44));
        FillRect(dc, &client, background);
        DeleteObject(background);
        const auto travel = static_cast<int>((elapsed / 8) % static_cast<ULONGLONG>(width > 200 ? width - 200 : 1));
        RECT card{travel, height / 3, travel + 200, height / 3 + 140};
        HBRUSH cardBrush = CreateSolidBrush(RGB(64, 156, 255));
        FillRect(dc, &card, cardBrush);
        DeleteObject(cardBrush);
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
        TextOutW(dc, card.left + 16, card.top + 16, L"dragging", 8);
    } else {
        HBRUSH background = CreateSolidBrush(RGB(0, 0, 0));
        FillRect(dc, &client, background);
        DeleteObject(background);
        const auto step = static_cast<int>((elapsed / 16) % 30);
        for (int block = 0; block < 30; ++block) {
            const auto x = (block * 97 + step * 13) % (width > 120 ? width - 120 : 1);
            const auto y = (block * 53 + step * 7) % (height > 120 ? height - 120 : 1);
            RECT area{x, y, x + 120, y + 120};
            HBRUSH brush = CreateSolidBrush(RGB((block * 8 + step * 5) % 256, (block * 3) % 256, 200));
            FillRect(dc, &area, brush);
            DeleteObject(brush);
        }
    }
    EndPaint(window, &paint);
    return 0;
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) {
        std::wcerr << L"Usage: display_scenario \\\\.\\DISPLAYn seconds\n";
        return 2;
    }
    const std::wstring name = argv[1];
    const auto seconds = std::stoi(argv[2]);

    Scenario scenario;
    auto pair = std::make_pair(&scenario, name.c_str());
    EnumDisplayMonitors(nullptr, nullptr, matchMonitor, reinterpret_cast<LPARAM>(&pair));
    if (!scenario.found) {
        std::wcerr << L"No such non-primary monitor: " << name << L"\n";
        return 1;
    }

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = draw;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW
    windowClass.lpszClassName = className;
    RegisterClassExW(&windowClass);

    // Borderless topmost window covering the monitor, so it survives focus changes.
    HWND window = CreateWindowExW(WS_EX_TOPMOST, className, L"ExtDisplay scenario",
        WS_POPUP | WS_VISIBLE, scenario.area.left, scenario.area.top,
        scenario.area.right - scenario.area.left, scenario.area.bottom - scenario.area.top,
        nullptr, nullptr, windowClass.hInstance, nullptr);
    if (!window) {
        std::wcerr << L"Could not create the scenario window\n";
        return 1;
    }
    startedAt = GetTickCount64();
    SetTimer(window, 1, 16, nullptr);
    ShowWindow(window, SW_SHOW);

    const auto deadline = GetTickCount64() + static_cast<ULONGLONG>(seconds) * 1000;
    MSG message{};
    while (GetTickCount64() < deadline) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        Sleep(5);
    }
    KillTimer(window, 1);
    DestroyWindow(window);
    std::cout << "scenario finished after " << seconds << " s\n";
    return 0;
}
