#pragma once
#include "PerkPolicy.h"
namespace haze::marksmanship {
constexpr bool endlessEligible(bool deathComplete,bool playerKill,bool actorAvailable,WeaponClass equipped,unsigned perkRank){
    return deathComplete&&playerKill&&actorAvailable&&equipped==WeaponClass::assault&&perkRank>=1&&perkRank<=3;
}
}
