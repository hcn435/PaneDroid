#include <windows.h>
#include <swdevice.h>
#include "extend_vdd.h"

#include <iostream>
#include <string>

namespace {
struct DeviceCreation {
    HANDLE ready;
    HRESULT result = E_PENDING;
};

void WINAPI created(HSWDEVICE, HRESULT result, void* context, PCWSTR instance) {
    auto& state = *static_cast<DeviceCreation*>(context);
    state.result = result;
    if (SUCCEEDED(result) && instance) {
        std::wcout << L"Created software device: " << instance << std::endl;
    }
    SetEvent(state.ready);
}
} // namespace

int main(int argc, char** argv) {
    bool vdd=false,diagnose=false;
    for(int i=1;i<argc;i++){
        if(std::string(argv[i])=="--vdd")vdd=true;
        else if(std::string(argv[i])=="--diagnose")diagnose=true;
        else return 2;
    }
    const wchar_t* instance=vdd?L"PaneDroidVDD":L"ExtDisplayPhase0";
    DeviceCreation creation{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    if (!creation.ready) {
        std::cerr << "CreateEvent failed: " << GetLastError() << '\n';
        return 1;
    }
    const wchar_t hardwareIds[] = L"ExtDisplayPhase0\0";
    SW_DEVICE_CREATE_INFO description{};
    description.cbSize = sizeof(description);
    description.pszInstanceId = instance;
    description.pszzHardwareIds = vdd ? L"MttVDD\0" : hardwareIds;
    description.pszDeviceDescription = L"Extended Display Phase 0";
    description.CapabilityFlags = SWDeviceCapabilitiesRemovable | SWDeviceCapabilitiesDriverRequired;
    HSWDEVICE device = nullptr;
    HRESULT result = SwDeviceCreate(instance, L"HTREE\\ROOT\\0", &description, 0, nullptr,
                                    created, &creation, &device);
    if (SUCCEEDED(result)) {
        const DWORD state = WaitForSingleObject(creation.ready, 10'000);
        result = state == WAIT_OBJECT_0 ? creation.result
                                       : HRESULT_FROM_WIN32(state == WAIT_TIMEOUT ? ERROR_TIMEOUT : GetLastError());
        if (SUCCEEDED(result)) {
            if(vdd) {
                for(int retry=0;retry<24 && !extendVdd();++retry)Sleep(200);
                for(int retry=0;retry<10 && !setVddMode();++retry)Sleep(180);
            }
            std::wcout << L"Press Enter to remove the software device." << std::endl;
            std::wstring line;
            if (diagnose) Sleep(15000);
            else std::getline(std::wcin, line);
        }
        SwDeviceClose(device);
    }
    CloseHandle(creation.ready);
    if (FAILED(result)) {
        std::cerr << "Software device creation failed: 0x" << std::hex << result << '\n';
        return 1;
    }
    return 0;
}



