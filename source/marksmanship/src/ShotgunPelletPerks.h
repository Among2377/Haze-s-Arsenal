#pragma once
#include <algorithm>
#include <array>
#include <span>
#include "../../native/src/ShotgunPolicy.h"

namespace haze::marksmanship {
struct ShotgunPelletPerkRule {
    unsigned family;
    std::array<unsigned,5> extraByRank;
};
// Heavy Payload: user-approved 1/2/3 additional pellets per shell.
inline constexpr std::array<ShotgunPelletPerkRule,1> shotgunPelletPerks{{{188,{1,2,3,0,0}}}};
template<class RankReader>
unsigned shotgunPelletBonus(std::span<const ShotgunPelletPerkRule> rules,RankReader readRank) {
    unsigned bonus=0;
    for(const auto& rule:rules){
        const auto rank=readRank(rule.family);
        if(rank==0||rank>rule.extraByRank.size())continue;
        // Saturating addition: malformed/stacked values cannot overflow.
        bonus+=std::min(rule.extraByRank[rank-1],unsigned(hazeShotgun::MaxPellets-1)-bonus);
    }
    return bonus;
}
}
