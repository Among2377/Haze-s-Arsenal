#pragma once
#include "TrueDirectionalMovementAPI.h"

// Optional integration. Use the published ownership API, never TDM offsets,
// settings or synthetic attack-state writes. Other yaw owners and target lock
// retain precedence. Called only from the player update on the game thread.
namespace hazeShotgunFacing {
inline TDM_API::IVTDM2* api=nullptr;
inline bool owned=false;
inline void connect(){
    api=static_cast<TDM_API::IVTDM2*>(TDM_API::RequestPluginAPI(TDM_API::InterfaceVersion::V2));
    SKSE::log::info("Shotgun facing: optional TDM V2 API={}",api!=nullptr);
}
inline void release(){
    if(api&&owned)api->ReleaseYawControl(SKSE::GetPluginHandle());
    owned=false;
}
inline void update(bool allowed){
    if(!api)return; // Vanilla facing stays in control when TDM is absent.
    auto p=RE::PlayerCharacter::GetSingleton();auto c=RE::PlayerCamera::GetSingleton();
    if(!allowed||!p||!c||!c->currentState||c->currentState->id!=RE::CameraState::kThirdPerson||
       api->GetTargetLockState()||!api->GetDirectionalMovementState()){
        release();return;
    }
    auto third=static_cast<RE::ThirdPersonState*>(c->currentState.get());
    // Same camera-facing target used by TDM's UpdateFacingCrosshair.
    const float yaw=p->GetAngleZ()+third->freeRotation.x;
    if(!std::isfinite(yaw)){release();return;}
    if(!owned){
        const auto result=api->RequestYawControl(SKSE::GetPluginHandle(),1.f);
        owned=result==TDM_API::APIResult::OK||result==TDM_API::APIResult::AlreadyGiven;
        if(!owned)return;
    }
    if(api->SetPlayerYaw(SKSE::GetPluginHandle(),yaw)!=TDM_API::APIResult::OK)release();
}
}
