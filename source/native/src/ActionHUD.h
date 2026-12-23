#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "ActionHudPolicy.h"
namespace hazeActionHUD {
inline PRISMA_UI_API::IVPrismaUI1* api=nullptr;
inline PrismaView view=0;
inline std::atomic_bool domReady=false;
inline bool shown=false,externalReticle=false,ownsCrosshair=false;
inline unsigned reloadStyle=1,cycleStyle=1,crosshairStyle=0,reticleColor=0,reticleGap=0;
inline float scale=1,reticleScale=1;
inline double elapsedUpdate=0,retry=0;
inline unsigned lastAction=0;
inline bool lastReticle=false;
struct Payload {
    unsigned action=0,style=0;
    int progress=0;
    float scale=1,reticleScale=1;
    bool reticle=false;
    unsigned color=0,gap=0;
    bool operator==(const Payload&) const = default;
};
inline Payload lastPayload;
inline bool hasPayload=false,lastEligible=false,lastBusy=false;
inline void report(){
    HAZE_DIAG_INFO("Action HUD: api={} view={} DOM={} eligible={} busy={} visible={} reloadStyle={} cycleStyle={} externalReticle={}",
        api!=nullptr,view,domReady.load(),lastEligible,lastBusy,shown,reloadStyle,cycleStyle,externalReticle);
}
inline void release(){
    vanillaAmmo::crosshairRequested=false;
    if(ownsCrosshair&&combat::smooth)combat::smooth->ReleaseCrosshairControl(SKSE::GetPluginHandle());
    ownsCrosshair=false;
    if(shown&&api&&view){api->Hide(view);shown=false;}
}
inline void init(){
    externalReticle=GetModuleHandleW(L"HazeSmoothCamCrosshair.dll")!=nullptr;
    api=hazeUI::acquire("HazeArsenal","Haze's Arsenal");
    if(!api){SKSE::log::warn("Action HUD unavailable: Magelight UI missing");return;}
    view=api->CreateView("HazeActionHUD/index.html",[](PrismaView){domReady=true;SKSE::log::info("Action HUD DOM ready");});
    if(view){api->Hide(view);api->SetOrder(view,2);}
    SKSE::log::info("Action HUD view created={} externalReticle={}",view,externalReticle);
}
inline void update(float dt,bool eligible,bool busy,bool cycling,bool queued,double elapsed,double length,bool shellLoading=false,int loaded=0,int capacity=0,bool scope=false){
    lastEligible=eligible;lastBusy=busy;
    if(!api||!view||!domReady||!eligible){release();return;}
    const unsigned action=busy?(cycling?cycleStyle:reloadStyle):0;
    bool reticle=!externalReticle;
    if(reticle&&combat::smooth){
        if(!ownsCrosshair){
            retry=std::max(0.0,retry-std::max(0.f,dt));
            if(retry<=0){
                auto result=combat::smooth->RequestCrosshairControl(SKSE::GetPluginHandle(),true);
                ownsCrosshair=result==SmoothCamAPI::APIResult::OK||result==SmoothCamAPI::APIResult::AlreadyGiven;
                if(!ownsCrosshair)retry=1;
            }
        }
        if(ownsCrosshair&&combat::smooth->GetCrosshairOwner()!=SKSE::GetPluginHandle())ownsCrosshair=false;
        reticle=ownsCrosshair;
    }
    vanillaAmmo::crosshairRequested=reticle;
    if(!action&&!reticle){release();return;}
    const bool displayReticle=reticle&&!scope;
    elapsedUpdate+=std::clamp(static_cast<double>(dt),0.0,.25);
    // Throttle animation samples, never the start/cancel/visibility transitions.
    const int progress=shellLoading&&!cycling?ufg::shellReloadProgress(loaded,capacity):ufg::actionProgress(busy,queued,elapsed,length);
    const unsigned gap=displayReticle?reticleGap:0;
    if(shown&&(!shellLoading||!hasPayload||progress==lastPayload.progress)&&action==lastAction&&displayReticle==lastReticle&&gap==lastPayload.gap&&elapsedUpdate<.05)return;
    lastAction=action;lastReticle=displayReticle;
    elapsedUpdate=0;
    const Payload payload{action,crosshairStyle,progress,scale,reticleScale,displayReticle,reticleColor,gap};
    if(!hasPayload||payload!=lastPayload){
        auto data=std::format("{{\"action\":{},\"progress\":{},\"scale\":{:.2f},\"reticle\":{},\"style\":{},\"reticleScale\":{:.2f},\"color\":{},\"gap\":{}}}",
            action,payload.progress,scale,displayReticle?"true":"false",crosshairStyle,reticleScale,reticleColor,payload.gap);
        api->InteropCall(view,"hazeActionUpdate",data.c_str());lastPayload=payload;hasPayload=true;
    }
    if(!shown){api->Show(view);shown=true;}
}
}
