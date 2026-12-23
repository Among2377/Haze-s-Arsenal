#pragma once
#include "PerkPolicy.h"
namespace haze::marksmanship {
inline constexpr float adsMovementMultiplier=.4f;
inline float restoreMovementPenalty(float slowed,float baseline,float recovery){
    if(!std::isfinite(slowed)||!std::isfinite(baseline)||!std::isfinite(recovery)||slowed<=0||baseline<=slowed)return slowed;
    return std::lerp(slowed,baseline,std::clamp(recovery,0.f,1.f));
}
// Four translation directions only; leave turning speed to the engine.
inline void restoreMovementSpeeds(float (&current)[5][2],const float (&ready)[5][2],float fraction){
    for(unsigned d=0;d<4;++d)for(unsigned gait=0;gait<2;++gait)
        current[d][gait]=restoreMovementPenalty(current[d][gait],ready[d][gait],fraction);
}
// Scale a fresh query result once. Existing race, encumbrance, perk and other
// mod multipliers remain composed; rotation and invalid engine sentinels stay
// unchanged. No ActorValue or shared movement record is modified.
inline float adsSpeedValue(float value,bool aiming,float reduction=.6f){
    if(!aiming||!std::isfinite(value)||!std::isfinite(reduction))return value;
    // The engine treats an effective zero as the default 100 percent.
    return (value==0?100.f:value)*(1.f-std::clamp(reduction,0.f,.95f));
}
inline void scaleAdsMovementSpeeds(float (&current)[5][2],bool aiming){
    if(!aiming)return;
    for(unsigned d=0;d<4;++d)for(unsigned gait=0;gait<2;++gait){
        auto& speed=current[d][gait];
        if(std::isfinite(speed)&&speed>0)speed*=adsMovementMultiplier;
    }
}
// A bounded observation after the input mode settles, not a per-shot logger.
// Call only during live player updates. Pauses/unequips invalidate the dwell.
struct MovementProbeGate {
    std::uint32_t weapon=0,flags=0;
    unsigned samples=0;
    float age=0;
    bool sampled=false;
    bool advance(float dt,std::uint32_t nextWeapon,std::uint32_t nextFlags){
        if(!nextWeapon){weapon=0;age=0;sampled=false;return false;}
        if(nextWeapon!=weapon||nextFlags!=flags){weapon=nextWeapon;flags=nextFlags;age=0;sampled=false;}
        if(sampled||samples>=24||!std::isfinite(dt)||dt<=0)return false;
        age+=std::min(dt,.1f);
        if(age<.35f)return false;
        sampled=true;++samples;return true;
    }
};
inline float movementRecovery(WeaponClass cls,bool reloading,bool cycling,unsigned rank){
    if(!reloading&&!cycling)return 0;
    switch(cls){
    case WeaponClass::assault:return reloading&&!cycling?rankValue(rank,std::array{.5f,.75f,1.f}):0;
    case WeaponClass::smg:return reloading&&!cycling&&rank==1?1.f:0;
    case WeaponClass::pistol:return reloading&&!cycling&&rank>=1&&rank<=2?1.f:0;
    case WeaponClass::dmr:return reloading&&!cycling?rankValue(rank,std::array{.5f,1.f}):0;
    case WeaponClass::sniper:case WeaponClass::shotgun:return rankValue(rank,std::array{.5f,1.f});
    default:return 0;
    }
}
}
