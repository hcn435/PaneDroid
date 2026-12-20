#pragma once
#include "vdd_identity.h"
#include <vector>
#include <set>
#include <tuple>

// Windows may initially clone the panel via the physical GPU. Only extend an
// isolated pair. Never switch the user's entire multi-monitor configuration.
inline bool extendVdd() {
    UINT32 n=0,m=0;
    if(GetDisplayConfigBufferSizes(QDC_ALL_PATHS,&n,&m) || !n)return false;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(n);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(m);
    if(QueryDisplayConfig(QDC_ALL_PATHS,&n,paths.data(),&m,modes.data(),nullptr))return false;
    using Key=std::tuple<LONG,DWORD,UINT32>;
    std::set<Key> targets,others,ours;
    bool found=false;
    for(UINT32 i=0;i<n;++i){
        const auto& p=paths[i];
        const auto& t=p.targetInfo;
        if(!t.targetAvailable && !(p.flags&DISPLAYCONFIG_PATH_ACTIVE))continue;
        targets.emplace(t.adapterId.HighPart,t.adapterId.LowPart,t.id);
        const bool own=isPaneVdd(t);
        found|=own;
        if(p.flags&DISPLAYCONFIG_PATH_ACTIVE){
            const auto& s=p.sourceInfo;
            (own?ours:others).emplace(s.adapterId.HighPart,s.adapterId.LowPart,s.id);
        }
    }
    if(!found || others.empty())return false;
    if(ours.size()==1 && !others.count(*ours.begin()))return true;
    if(targets.size()!=2 || others.size()!=1)return false;
    return SetDisplayConfig(0,nullptr,0,nullptr,SDC_APPLY|SDC_TOPOLOGY_EXTEND)==ERROR_SUCCESS;
}

#include "../server/src/capture/pane_target.h"
inline bool setVddMode() {
    UINT32 n=0,m=0;
    if(GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS,&n,&m)||!n)return false;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(n);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(m);
    if(QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS,&n,paths.data(),&m,modes.data(),nullptr))return false;
    for(UINT32 i=0;i<n;++i){
        const auto& p=paths[i];
        if(!isPaneVdd(p.targetInfo))continue;
        DISPLAYCONFIG_SOURCE_DEVICE_NAME s{};
        s.header={DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME,sizeof(s),p.sourceInfo.adapterId,p.sourceInfo.id};
        if(DisplayConfigGetDeviceInfo(&s.header)||!paneTarget(s.viewGdiDeviceName))continue;
        DEVMODEW mode{};
        mode.dmSize=sizeof(mode);
        if(!EnumDisplaySettingsW(s.viewGdiDeviceName,ENUM_CURRENT_SETTINGS,&mode))continue;
        if(mode.dmPelsWidth==1920&&mode.dmPelsHeight==1080)return true;
        mode.dmPelsWidth=1920;
        mode.dmPelsHeight=1080;
        mode.dmDisplayFrequency=60;
        mode.dmFields=DM_PELSWIDTH|DM_PELSHEIGHT|DM_DISPLAYFREQUENCY;
        return ChangeDisplaySettingsExW(s.viewGdiDeviceName,&mode,nullptr,CDS_TEST,nullptr)==DISP_CHANGE_SUCCESSFUL &&
               ChangeDisplaySettingsExW(s.viewGdiDeviceName,&mode,nullptr,0,nullptr)==DISP_CHANGE_SUCCESSFUL;
    }
    return false;
}
