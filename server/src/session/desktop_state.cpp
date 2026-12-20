#include "desktop_state.h"

#include <windows.h>

#include <string>

namespace extdisplay {
namespace {
std::wstring DesktopName(HDESK desktop) {
    wchar_t name[256]{};
    DWORD needed = 0;
    if (!GetUserObjectInformationW(desktop, UOI_NAME, name, sizeof(name), &needed)) return {};
    return std::wstring(name);
}
} // namespace

bool DesktopIsAccessible() {
    // A locked workstation or a switched-away session does not allow opening the input desktop.
    // This is a read-only probe: it never switches or unlocks the desktop.
    HDESK input = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (!input) {
        const auto error = GetLastError();
        if (error == ERROR_ACCESS_DENIED || error == ERROR_INVALID_HANDLE) return false;
        // Any other failure is not evidence of a lock, so keep streaming rather than stalling.
        return true;
    }
    const auto inputName = DesktopName(input);
    CloseDesktop(input);
    if (inputName.empty()) return true;

    // The process draws on its own assigned desktop; the stream is only valid when they match.
    const auto current = GetThreadDesktop(GetCurrentThreadId());
    if (!current) return true;
    const auto currentName = DesktopName(current);
    if (currentName.empty()) return true;
    return lstrcmpiW(inputName.c_str(), currentName.c_str()) == 0;
}
} // namespace extdisplay
