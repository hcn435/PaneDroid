#pragma once
#include <windows.h>
#include <string>
#include <vector>
#include "../../../driver/vdd_identity.h"

// Match the active target adapter, not the render GPU or a remembered DISPLAY number.
inline bool paneTarget(const wchar_t* name) {
    UINT32 count=0, modes=0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&count,&modes)!=ERROR_SUCCESS || !count) return false;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(count);
    std::vector<DISPLAYCONFIG_MODE_INFO> config(modes);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&count,paths.data(),&modes,config.data(),nullptr)!=ERROR_SUCCESS) return false;
    unsigned matches=0;
    for (UINT32 i=0;i<count;++i) {
        const auto& path=paths[i];
        DISPLAYCONFIG_SOURCE_DEVICE_NAME src{};
        src.header={DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME,sizeof(src),path.sourceInfo.adapterId,path.sourceInfo.id};
        if (DisplayConfigGetDeviceInfo(&src.header)!=ERROR_SUCCESS) return false;
        if (_wcsicmp(name,src.viewGdiDeviceName)!=0) continue;
        if (++matches!=1) return false; // do not use cloned outputs
        if (isPaneVdd(path.targetInfo)) continue;
        DISPLAYCONFIG_ADAPTER_NAME adapter{};
        adapter.header={DISPLAYCONFIG_DEVICE_INFO_GET_ADAPTER_NAME,sizeof(adapter),path.targetInfo.adapterId,0};
        if (DisplayConfigGetDeviceInfo(&adapter.header)!=ERROR_SUCCESS) return false;
        const wchar_t prefix[]=LR"(\\?\SWD#ExtDisplayPhase0#ExtDisplayPhase0#)";
        const wchar_t vdd[]=LR"(\\?\SWD#PaneDroidVDD#PaneDroidVDD#)";
        if (_wcsnicmp(adapter.adapterDevicePath,prefix,_countof(prefix)-1)!=0 &&
            _wcsnicmp(adapter.adapterDevicePath,vdd,_countof(vdd)-1)!=0) return false;
    }
    if (matches!=1) return false;
    DISPLAY_DEVICEW device{};
    device.cb=sizeof(device);
    for (DWORD n=0;EnumDisplayDevicesW(nullptr,n,&device,0);++n) {
        if (!_wcsicmp(device.DeviceName,name))
            return (device.StateFlags & (DISPLAY_DEVICE_PRIMARY_DEVICE|DISPLAY_DEVICE_ATTACHED_TO_DESKTOP))==DISPLAY_DEVICE_ATTACHED_TO_DESKTOP;
    }
    return false;
}

