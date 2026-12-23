#pragma once
#define SMOOTHCAM_API_COMMONLIB
#include "SmoothCamAPI.h"
#include "../../native/src/HazeMagelight.h"   // Magelight UI host (PrismaUI V1 interface)
#include <atomic>
#include "ReticlePolicy.h"
namespace hazeCrosshair {
inline SmoothCamAPI::IVSmoothCam2* smooth=nullptr;
inline PRISMA_UI_API::IVPrismaUI1* prisma=nullptr;
inline PrismaView view=0;
inline std::atomic_bool domReady=false,session=false;
inline bool shown=false,owned=false;
inline std::atomic_bool installed=false,mainBridge=false;
// r7: original guns present in the load order, copied once at install (from Main's HazeOriginalWeapons,
// else the fixed list with absent records skipped).
inline std::array<const RE::TESObjectWEAP*,64> forms{};
inline std::array<std::uint32_t,64> formLocals{};
inline std::uint32_t formCount=0;
inline bool (*adsActive)(std::uint32_t)=nullptr;
inline bool (*scopeActive)(std::uint32_t)=nullptr;
inline bool (*aimPrediction)(std::uint32_t,float*,float*)=nullptr;   // Main HazeAimPrediction (optional)
inline bool (*foreignCamera)()=nullptr;   // Main HazeForeignCameraOwner (another mod drives the camera)
inline float appliedDx=0,appliedDy=0;
// weapons registered by keyword (modification extras) and their profile local
// IDs, copied once from Main at install. local() runs inside hooks on SmoothCam private
// functions, so it must stay a plain array compare: no call into another DLL, no hashing.
inline std::array<const RE::TESObjectWEAP*,64> extraForms{};
inline std::array<std::uint32_t,64> extraLocals{};
inline std::uint32_t extraCount=0;
inline double retryAfter=0;
inline std::atomic_uint style=0,reticleColor=0;
inline unsigned appliedColor=99;
inline unsigned appliedStyle=99;
inline std::atomic_uint reticleGap=0;
inline unsigned appliedGap=0;
inline std::atomic<float> reticleScale=1.f;
inline float appliedScale=-1;
inline void applyStyle(){
    if(!prisma||!view||!domReady)return;
    auto selected=style.load();
    auto scale=reticleScale.load();
    auto color=reticleColor.load();
    auto gap=reticleGap.load(std::memory_order_relaxed);
    if(appliedStyle==selected&&appliedScale==scale&&appliedColor==color&&appliedGap==gap)return;
    auto value=std::format("{{\"style\":{},\"scale\":{:.2f},\"color\":{},\"gap\":{}}}",selected,scale,color,gap);
    prisma->InteropCall(view,"hazeSetCrosshairAppearance",value.c_str());
    appliedStyle=selected;appliedScale=scale;appliedColor=color;appliedGap=gap;
}
inline RE::GFxMovieView* hiddenMovie=nullptr;
inline std::optional<bool> savedVisible;
inline REL::Relocation<void(*)(RE::HUDMenu*,float,std::uint32_t)> originalHud;
inline std::uint32_t local(RE::TESObjectWEAP* gun){
    if(!installed.load(std::memory_order_acquire)||!gun)return 0;
    for(std::uint32_t i=0;i<formCount;++i)if(forms[i]==gun)return formLocals[i];
    for(std::uint32_t i=0;i<extraCount;++i)if(extraForms[i]==gun)return extraLocals[i]; // extra -> its profile
    return 0;
}
inline bool boltTrajectory(RE::TESObjectWEAP* gun){
    // Retired compatibility query; settings and older callers cannot enable it.
    return false;
}
inline void hideView(){if(shown&&prisma&&view){prisma->Hide(view);shown=false;}}
inline void release(){
    hideView();
    if(owned&&smooth){smooth->ReleaseCrosshairControl(SKSE::GetPluginHandle());owned=false;}
}
inline bool gameplay(){
    auto p=RE::PlayerCharacter::GetSingleton();auto c=RE::PlayerCamera::GetSingleton();auto ui=RE::UI::GetSingleton();
    if(!session||!installed||!p||!c||!c->currentState||!ui||ui->GameIsPaused()||!ui->IsMenuOpen("HUD Menu")||p->IsDead()||!p->IsWeaponDrawn()||p->IsOnMount())return false;
    if(c->currentState->id!=RE::CameraState::kFirstPerson&&c->currentState->id!=RE::CameraState::kThirdPerson)return false;
    if(c->cameraTarget&&c->cameraTarget.get().get()!=p)return false;
    if(!prisma||!view||!domReady||prisma->HasAnyActiveFocus())return false;
    if(smooth&&smooth->GetCameraOwner()!=SKSE::PluginHandle(-1))return false;
    if(foreignCamera&&foreignCamera())return false;
    static const std::array<RE::BSFixedString,17> menus{"Console","InventoryMenu","MagicMenu","ContainerMenu","BarterMenu","Crafting Menu","MapMenu","Journal Menu","Dialogue Menu","FavoritesMenu","Loading Menu","Main Menu","TweenMenu","Book Menu","Lockpicking Menu","Sleep/Wait Menu","RaceSex Menu"};
    for(const auto& name:menus)if(ui->IsMenuOpen(name))return false;
    auto controls=RE::ControlMap::GetSingleton();
    return controls&&controls->IsFightingControlsEnabled();
}
inline void restore(RE::GFxMovieView* movie){
    RE::GFxValue clip;
    if(savedVisible&&movie&&movie==hiddenMovie&&movie->GetVariable(&clip,"_root.HUDMovieBaseInstance.Crosshair")&&clip.IsDisplayObject()){
        RE::GFxValue::DisplayInfo info;info.SetVisible(*savedVisible);clip.SetDisplayInfo(info);
    }
    savedVisible.reset();hiddenMovie=nullptr;
}
inline void advanceHud(RE::HUDMenu* menu,float dt,std::uint32_t time){
    restore(menu->uiMovie.get());
    originalHud(menu,dt,time); // Chains the main mod's arrow-count suppression.
    auto p=RE::PlayerCharacter::GetSingleton();auto object=p?p->GetEquippedObject(false):nullptr;
    auto gun=object?object->As<RE::TESObjectWEAP>():nullptr;
    // Ordinary weapons need no menu/API ownership checks.
    if(!local(gun)||!gameplay()){release();retryAfter=0;return;}
    auto movie=menu->uiMovie.get();RE::GFxValue clip,root;
    if(!movie||!movie->GetVariable(&clip,"_root.HUDMovieBaseInstance.Crosshair")||!clip.IsDisplayObject()||!movie->GetVariable(&root,"_root.HUDMovieBaseInstance")||!root.IsDisplayObject()){release();return;}
    RE::GFxValue::DisplayInfo rootInfo;
    if(!root.GetDisplayInfo(&rootInfo)||!rootInfo.GetVisible()||rootInfo.GetAlpha()<=0){release();return;}
    // Acquiring only on a transition avoids per-frame API reset/preset writes.
    if(smooth&&!owned){
        retryAfter=std::max(0.0,retryAfter-std::max(0.f,dt));
        if(retryAfter>0)return;
        auto result=smooth->RequestCrosshairControl(SKSE::GetPluginHandle(),true);
        owned=result==SmoothCamAPI::APIResult::OK||result==SmoothCamAPI::APIResult::AlreadyGiven;
        if(!owned){hideView();retryAfter=1;return;}
    }
    if(smooth&&smooth->GetCrosshairOwner()!=SKSE::GetPluginHandle()){owned=false;hideView();return;}
    RE::GFxValue::DisplayInfo previous;
    if(!clip.GetDisplayInfo(&previous)){release();return;}
    RE::GFxValue::DisplayInfo hidden;hidden.SetVisible(false);
    if(!clip.SetDisplayInfo(hidden)){release();return;}
    savedVisible=previous.GetVisible();hiddenMovie=movie;
    if(scopeActive&&scopeActive(gun->GetFormID())){hideView();return;}
    applyStyle();
    {   // predicted aim point offset (none = centred)
        float dx=0,dy=0;
        if(!(aimPrediction&&aimPrediction(gun->GetFormID(),&dx,&dy)))dx=dy=0;
        if(std::fabs(dx-appliedDx)>2e-4f||std::fabs(dy-appliedDy)>2e-4f){
            prisma->InteropCall(view,"hazeSetCrosshairOffset",std::format("{{\"x\":{:.5f},\"y\":{:.5f}}}",dx,dy).c_str());appliedDx=dx;appliedDy=dy;}
    }
    if(!shown){prisma->Show(view);shown=true;}
}
inline void initDisplay(){
    const auto config=std::filesystem::absolute("Data/MCM/Settings/Haze_Arsenal.ini");
    reticleColor=std::min(4u,GetPrivateProfileIntW(L"Crosshair",L"iColor",0,config.c_str()));
    style=hazeReticleStyle::clean(GetPrivateProfileIntW(L"Crosshair",L"iStyle",0,config.c_str()));
    wchar_t buffer[64]{};GetPrivateProfileStringW(L"Crosshair",L"fScale",L"1",buffer,64,config.c_str());
    auto scale=std::wcstof(buffer,nullptr);reticleScale=hazeReticleStyle::cleanScale(scale);
    prisma=hazeUI::acquire("HazeArsenalCrosshair","Haze's Arsenal crosshair");
    if(!prisma){SKSE::log::warn("Magelight UI absent: centered crosshair unavailable");return;}
    view=prisma->CreateView("HazeCrosshair/index.html",[](PrismaView){domReady=true;SKSE::log::info("Centered crosshair DOM ready");});
    if(!view)return;
    prisma->Hide(view);prisma->SetOrder(view,1);
    REL::Relocation<std::uintptr_t> table{RE::VTABLE_HUDMenu[0]};originalHud=table.write_vfunc(0x5,advanceHud);
}
inline void apiMessage(std::uint32_t type){
    auto messaging=SKSE::GetMessagingInterface();
    if(type==SKSE::MessagingInterface::kPostLoad){
        // only SmoothCam.dll itself counts (CINEMACAM's SmoothCam API Bridge also answers as "SmoothCam").
        if(!GetModuleHandleW(L"SmoothCam.dll")){SKSE::log::info("SmoothCam.dll not loaded: SmoothCam crosshair ownership not used");return;}
        if(!SmoothCamAPI::RegisterInterfaceLoaderCallback(messaging,[](void* api,SmoothCamAPI::InterfaceVersion v){
            if(v==SmoothCamAPI::InterfaceVersion::V2){smooth=static_cast<SmoothCamAPI::IVSmoothCam2*>(api);SKSE::log::info("SmoothCam crosshair ownership API connected");}
        }))SKSE::log::warn("SmoothCam API registration unavailable");
    }
    if(type==SKSE::MessagingInterface::kPostPostLoad){
        if(GetModuleHandleW(L"SmoothCam.dll")&&!SmoothCamAPI::RequestInterface(messaging,SmoothCamAPI::InterfaceVersion::V2))SKSE::log::warn("SmoothCam API request unavailable");
    }
}
}
