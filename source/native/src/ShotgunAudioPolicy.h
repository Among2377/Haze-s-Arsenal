#pragma once
#include <cstdint>
#include "GunTraits.h"
namespace hazeShotgunAudio {
// Caller must establish Haze ownership before passing these local FormIDs.
constexpr bool fireOnly(std::uint32_t local) {
    return hazeGun::of(local).fireOnly;   // gun table
}
// V8: the Remington pump and the M1887 lever play the core's
// ChargingHandle sound: started here, its two clacks fall on the rear (.2 s) and front (.5 s) end of the .7 s stroke.
constexpr double pumpCueAt=.07;
constexpr bool pumpCue(std::uint32_t local) {
    const auto s=hazeGun::of(local).shotgun;return s==hazeGun::Shotgun::rem870||s==hazeGun::Shotgun::winchester;
}
constexpr bool reloadCue(std::uint32_t local,bool individualRounds,bool cycling) {
    return !individualRounds&&!(cycling&&fireOnly(local));
}
}
