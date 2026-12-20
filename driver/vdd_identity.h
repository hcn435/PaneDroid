#pragma once
#include <windows.h>
#include <cfgmgr32.h>
#include <string>
#include <algorithm>
#pragma comment(lib,"cfgmgr32.lib")

inline bool isPaneVdd(const DISPLAYCONFIG_PATH_TARGET_INFO& target) {
    DISPLAYCONFIG_TARGET_DEVICE_NAME t{};
    t.header={DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME,sizeof(t),target.adapterId,target.id};
    if(DisplayConfigGetDeviceInfo(&t.header))return false;
    std::wstring path=t.monitorDevicePath;
    auto end=path.rfind(L"#{");
    if(path.size()<5 || end==std::wstring::npos || end<=4)return false;
    auto instance=path.substr(4,end-4);
    std::replace(instance.begin(),instance.end(),L'#',L'\\');
    DEVINST node{},parent{};
    WCHAR id[MAX_DEVICE_ID_LEN]{};
    return CM_Locate_DevNodeW(&node,instance.data(),CM_LOCATE_DEVNODE_NORMAL)==CR_SUCCESS &&
           CM_Get_Parent(&parent,node,0)==CR_SUCCESS &&
           CM_Get_Device_IDW(parent,id,MAX_DEVICE_ID_LEN,0)==CR_SUCCESS &&
           !_wcsicmp(id,LR"(SWD\PaneDroidVDD\PaneDroidVDD)");
}
