#pragma once
#include "Magazine.h"
#include <array>
#include <cstddef>
namespace ufg {
template<std::size_t N>
bool selectMagazine(Magazine& current, std::array<Magazine,N>& bank, std::size_t& active, std::size_t target) {
    if(target>=N || (current.pending&&current.authorized))return false;
    if(target==active)return true;
    current.cancel();current.invalidateUnstarted();current.unequip();bank[active]=current;
    auto previous=current.sequence;
    active=target;current=bank[target];
    const bool owed=current.afterLoadOwed;   // (review C M-1): restore clears it
    current.restore(current.loaded,previous,current.shots,current.fault,current.needsCycle,current.cycleBlocked);
    current.afterLoadOwed=owed&&current.needsCycle;
    return true;
}
}
