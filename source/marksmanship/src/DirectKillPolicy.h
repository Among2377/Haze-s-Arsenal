#pragma once
#include "PerkPolicy.h"

namespace haze::marksmanship {
struct DirectDamageReceipt {
    std::uint32_t target=0,weapon=0;
    WeaponClass cls=WeaponClass::none;
    bool consumed=false;
};
inline thread_local DirectDamageReceipt* directDamage=nullptr;
struct DirectDamageScope {
    DirectDamageReceipt receipt;
    DirectDamageReceipt* previous;
    bool ownsScope;
    // HandleHits and ProcessImpacts can nest for the same synchronous impact.
    // Explicit direct-damage calls use their own isolated receipt instead.
    explicit DirectDamageScope(bool reuseCurrent=false):previous(directDamage),ownsScope(!reuseCurrent||!previous){
        if(ownsScope)directDamage=&receipt;
    }
    ~DirectDamageScope(){if(ownsScope)directDamage=previous;}
    DirectDamageScope(const DirectDamageScope&)=delete;
    DirectDamageScope& operator=(const DirectDamageScope&)=delete;
};
inline DirectDamageReceipt takeDirectKill(std::uint32_t victim,bool playerKiller,bool patchEnabled){
    if(!patchEnabled||!playerKiller||!victim||!directDamage||directDamage->consumed||
       directDamage->target!=victim||!directDamage->weapon||directDamage->cls==WeaponClass::none)return {};
    auto result=*directDamage;directDamage->consumed=true;return result;
}
inline int bloodMoneyGold(float skill,unsigned rank){
    if(!std::isfinite(skill)||skill<=0||rank<1||rank>3)return 0;
    return static_cast<int>(std::floor(std::min(skill,100.f)*rankValue(rank,std::array{1.f,1.5f,2.f})));
}
}
