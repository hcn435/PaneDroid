#include <windows.h>

#include <iomanip>
#include <iostream>
#include <string_view>
#include <vector>

int wmain(int argc, wchar_t** argv) {
    if (argc == 4 && std::wstring_view(argv[1]) == L"--mode") {
        const std::wstring_view resolution = argv[3];
        if (resolution != L"1280x720" && resolution != L"1920x1080") {
            return 2;
        }
        DISPLAY_DEVICEW display{};
        display.cb = sizeof(display);
        bool isSecondary = false;
        for (DWORD index = 0; EnumDisplayDevicesW(nullptr, index, &display, 0); ++index) {
            if (std::wstring_view(argv[2]) == display.DeviceName) {
                isSecondary = (display.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) != 0
                    && (display.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) == 0;
                break;
            }
        }
        if (!isSecondary) {
            std::cerr << "Expected an attached non-primary display\n";
            return 2;
        }
        DEVMODEW mode{};
        mode.dmSize = sizeof(mode);
        mode.dmPelsWidth = resolution == L"1280x720" ? 1280 : 1920;
        mode.dmPelsHeight = resolution == L"1280x720" ? 720 : 1080;
        mode.dmDisplayFrequency = 60;
        mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
        LONG result = ChangeDisplaySettingsExW(argv[2], &mode, nullptr, CDS_TEST, nullptr);
        if (result == DISP_CHANGE_SUCCESSFUL) {
            result = ChangeDisplaySettingsExW(argv[2], &mode, nullptr, 0, nullptr);
        }
        std::cout << "ChangeDisplaySettingsEx: " << result << '\n';
        if (result != DISP_CHANGE_SUCCESSFUL) {
            return 1;
        }
    } else if (argc == 2 && std::wstring_view(argv[1]) == L"--extend") {
        const LONG result = SetDisplayConfig(0, nullptr, 0, nullptr, SDC_APPLY | SDC_TOPOLOGY_EXTEND);
        std::cout << "SetDisplayConfig extend: " << result << '\n';
        if (result != ERROR_SUCCESS) {
            return 1;
        }
    } else if (argc != 1) {
        std::cerr << "Usage: display_paths [--extend | --mode SECONDARY_DISPLAY 1280x720|1920x1080]\n";
        return 2;
    }
    constexpr UINT32 flags = QDC_ALL_PATHS;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths;
    std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    UINT32 pathCount = 0;
    UINT32 modeCount = 0;
    LONG result = ERROR_INSUFFICIENT_BUFFER;
    for (int attempt = 0; attempt < 4 && result == ERROR_INSUFFICIENT_BUFFER; ++attempt) {
        result = GetDisplayConfigBufferSizes(flags, &pathCount, &modeCount);
        if (result != ERROR_SUCCESS) {
            break;
        }
        paths.resize(pathCount);
        modes.resize(modeCount);
        result = QueryDisplayConfig(flags, &pathCount, paths.data(), &modeCount, modes.data(), nullptr);
    }
    if (result != ERROR_SUCCESS) {
        std::cerr << "QueryDisplayConfig error: " << result << '\n';
        return 1;
    }
    std::wcout << L"Display paths: " << pathCount << L'\n';
    for (UINT32 index = 0; index < pathCount; ++index) {
        const auto& path = paths[index];
        const auto& target = path.targetInfo;
        if (!(path.flags & DISPLAYCONFIG_PATH_ACTIVE) && !target.targetAvailable) {
            continue;
        }
        DISPLAYCONFIG_TARGET_DEVICE_NAME name{};
        name.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
        name.header.size = sizeof(name);
        name.header.adapterId = target.adapterId;
        name.header.id = target.id;
        const LONG nameResult = DisplayConfigGetDeviceInfo(&name.header);
        DISPLAYCONFIG_ADAPTER_NAME adapter{};
        adapter.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_ADAPTER_NAME;
        adapter.header.size = sizeof(adapter);
        adapter.header.adapterId = target.adapterId;
        const LONG adapterResult = DisplayConfigGetDeviceInfo(&adapter.header);
        const auto modeIndex = path.sourceInfo.modeInfoIdx;
        if ((path.flags & DISPLAYCONFIG_PATH_ACTIVE) && modeIndex < modeCount
                && modes[modeIndex].infoType == DISPLAYCONFIG_MODE_INFO_TYPE_SOURCE) {
            const auto& mode = modes[modeIndex].sourceMode;
            std::wcout << L"  position=" << mode.position.x << L',' << mode.position.y
                       << L" source-size=" << mode.width << L'x' << mode.height << L'\n';
        }
        std::wcout << L"  active=" << ((path.flags & DISPLAYCONFIG_PATH_ACTIVE) != 0)
                   << L" source=" << path.sourceInfo.id
                   << L" available=" << target.targetAvailable << L" technology=" << target.outputTechnology
                   << L" luid=" << std::hex << static_cast<UINT32>(target.adapterId.HighPart)
                   << L':' << target.adapterId.LowPart << std::dec << L" target=" << target.id << L'\n'
                   << L"    name=" << (nameResult == ERROR_SUCCESS ? name.monitorFriendlyDeviceName : L"(unavailable)")
                   << L" monitor=" << (nameResult == ERROR_SUCCESS ? name.monitorDevicePath : L"(unavailable)") << L'\n'
                   << L"    adapter=" << (adapterResult == ERROR_SUCCESS ? adapter.adapterDevicePath : L"(unavailable)") << L'\n';
    }
    return 0;
}
