#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include "AllWeapons.h"   // generated from gun_table.json
namespace hazeCrosshair {
inline bool adsFovOffset(float base,float ordinary,float zoom,float& output) noexcept {
    const float unzoomed=base+ordinary;
    if(!std::isfinite(base)||!std::isfinite(unzoomed)||unzoomed<5.f||unzoomed>150.f||!std::isfinite(zoom)||zoom<=1.f||zoom>20.f)return false;
    constexpr float rad=.0174532925199433f;
    const float desired=2.f*std::atan(std::tan(unzoomed*rad*.5f)/zoom)/rad;
    if(!std::isfinite(desired)||desired<=0)return false;
    output=desired-base;return true;
}
// Retired ABI policy is unconditional: even old enabled settings and matching
// old DLLs cannot re-enable the special sniper prediction/flight path.
constexpr bool retiredPrecisionEnabled(){return false;}
constexpr unsigned retiredFlightCapability(){return 0;}
constexpr bool precision(bool,bool,bool,bool,bool,bool,bool,bool,bool){return retiredPrecisionEnabled();}
// ADS owns the third-person ready state for these Haze weapons. Native
// physical LMB is still a trigger, but must not add a second camera aim/zoom.
// Outside the explicit feature context, preserve SmoothCam's original query.
constexpr bool scopedADSBowDrawn(bool original,unsigned featureWeapon,unsigned equippedWeapon,
    bool player,bool thirdPerson,bool ownGun,bool aiming){
    return player&&thirdPerson&&ownGun&&featureWeapon&&featureWeapon==equippedWeapon?aiming:original;
}
// SmoothCam's offset query returns four floats through a caller-owned buffer.
// Keep the other two components untouched when removing bow-aim magnification.
struct AimOffsetVector {float side,zoom,up,fov;};
struct ADSOffsetLease {
    AimOffsetVector before{};std::uint32_t weapon=0;
    void reset(){weapon=0;}
    bool update(bool allowed,bool aiming,std::uint32_t gun,AimOffsetVector& value){
        if(!allowed||!gun){reset();return false;}
        if(!std::isfinite(value.side)||!std::isfinite(value.zoom)||!std::isfinite(value.up)||!std::isfinite(value.fov)){reset();return false;}
        if(!aiming){before=value;weapon=gun;return false;}
        if(gun!=weapon)return false;
        value=before;return true;
    }
};
static_assert(sizeof(AimOffsetVector)==16&&alignof(AimOffsetVector)==alignof(float));
static_assert(offsetof(AimOffsetVector,zoom)==4&&offsetof(AimOffsetVector,up)==8&&offsetof(AimOffsetVector,fov)==12);
constexpr bool useOrdinaryAimOffsets(bool session,bool player,bool thirdPerson,bool weaponDrawn,
    bool ownGun,bool cameraEnabled,bool cameraFree,bool userDefined,unsigned action){
    return session&&player&&thirdPerson&&weaponDrawn&&ownGun&&cameraEnabled&&cameraFree&&!userDefined&&action==10;
}
inline bool replaceAimOffsets(AimOffsetVector& offsets,float ordinaryZoom,float ordinaryFOV) noexcept {
    if(!std::isfinite(ordinaryZoom)||!std::isfinite(ordinaryFOV)||
       !std::isfinite(offsets.side)||!std::isfinite(offsets.zoom)||
       !std::isfinite(offsets.up)||!std::isfinite(offsets.fov))return false;
    offsets.zoom=ordinaryZoom;
    offsets.fov=ordinaryFOV;
    return true;
}
}
