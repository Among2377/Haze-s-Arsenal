#pragma once
#include <array>

namespace haze::marksmanship {
// A linked PERK chain may retain earlier ranks. The highest owned rank replaces
// its predecessor; purchase discounts must never multiply each owned rank.
constexpr unsigned merchantOwnedRank(const std::array<bool,3>& owned) noexcept {
    for(unsigned r=3;r>0;--r)if(owned[r-1])return r;
    return 0;
}
// reference values for Skyrim's merchant-specific Mod Buy Prices
// entry point. All Haze stock is eligible; there is no native item-category
// filter. The engine PERK conditions enforce readiness, Haze and highest rank.
constexpr float merchantBuyMultiplier(bool buying,bool effectsReady,
    bool hazeTrader,unsigned rank) noexcept {
    if(!buying||!effectsReady||!hazeTrader)return 1.f;
    constexpr std::array values{.8f,.65f,.5f};
    return rank>=1&&rank<=values.size()?values[rank-1]:1.f;
}
}
