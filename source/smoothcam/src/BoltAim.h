#pragma once
#include "AimRelay.h"
// Common ADS readiness for every registered Haze gun. The former sniper-only
// crosshair relay and held-LMB recovery are retired; no precision query exists.
namespace hazeCrosshair {
using BowDrawn=bool(*)(const RE::Actor*);
using AimWeapon=unsigned(*)();
inline BowDrawn originalBowDrawn=nullptr;
inline void* adsReadyRelay=nullptr;
inline AimWeapon playerADSContextWeapon=nullptr;
inline bool adsReadyInstalled=false;
inline bool adsBowDrawn(const RE::Actor* actor){
    const bool original=originalBowDrawn(actor);
    if(!session||!mainBridge||!playerADSContextWeapon||!adsActive||actor!=RE::PlayerCharacter::GetSingleton())return original;
    const auto context=playerADSContextWeapon();if(!context)return original;
    auto object=actor->GetEquippedObject(false);
    auto gun=object?object->As<RE::TESObjectWEAP>():nullptr;
    auto camera=RE::PlayerCamera::GetSingleton();
    const bool third=camera&&camera->currentState&&camera->currentState->id==RE::CameraState::kThirdPerson;
    if(!smooth||!smooth->IsCameraEnabled()||smooth->GetCameraOwner()!=SKSE::PluginHandle(-1))return original;
    return scopedADSBowDrawn(original,context,gun?gun->GetFormID():0,true,third,local(gun)!=0,adsActive(context));
}
inline void installADSReady(std::uintptr_t base,const hazeSmoothRuntime::Profile& profile){
    if(adsReadyInstalled||!mainBridge||!adsActive)return;
    auto main=GetModuleHandleW(L"UFGNative.dll");
    playerADSContextWeapon=main?reinterpret_cast<AimWeapon>(GetProcAddress(main,"HazeThirdPersonADSContextWeapon")):nullptr;
    if(!playerADSContextWeapon){SKSE::log::warn("Common ADS context bridge absent; native camera ready query retained");return;}
    // Exact original DLL SHA256 gate precedes this private function access.
    auto entry=profile.bowDrawn.checked(base);
    if(!entry){SKSE::log::warn("Common ADS ready query disabled: SmoothCam entry changed");return;}
    // SmoothCam camera queries keep private live registers such as R9 across
    // this call. A C++ detour may clobber them even with the public ABI.
    // Preserve volatile inputs around our policy callback, returning only AL/RAX.
    auto relay=hazeAimRelay::allocate(reinterpret_cast<std::uintptr_t>(adsBowDrawn));
    if(!relay){SKSE::log::warn("Common ADS ready relay allocation failed; original query retained");return;}
    auto status=MH_CreateHook(entry,relay,reinterpret_cast<void**>(&originalBowDrawn));
    if(status!=MH_OK){hazeAimRelay::release(relay);SKSE::log::warn("Common ADS ready query create failed {}",int(status));return;}
    status=MH_EnableHook(entry);
    if(status!=MH_OK){
        const auto removed=MH_RemoveHook(entry);
        if(removed==MH_OK){originalBowDrawn=nullptr;hazeAimRelay::release(relay);}
        else {
            // Do not free executable code while a failed remove could still
            // leave MinHook referring to it. Keep the trampoline valid too.
            adsReadyRelay=relay;
            SKSE::log::warn("Common ADS ready query remove failed {}; relay retained safely",int(removed));
        }
        SKSE::log::warn("Common ADS ready query enable failed {}",int(status));return;
    }
    adsReadyRelay=relay;
    adsReadyInstalled=true;
    SKSE::log::info("Common ADS Haze ready query installed for every gun; private leaf volatile registers preserved; RMB chooses camera readiness, no sniper-specific reticle recovery");
}
}
