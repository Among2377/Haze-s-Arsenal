#pragma once
#include <atomic>
#include <cstdint>
namespace hazeADS {
// Published only by the main gameplay thread. An exact full FormID prevents
// NPCs/other guns from inheriting the player's ADS benefit. At launch this is
// also copied into the projectile's perk context; later aim changes do not
// retroactively change an in-flight shot's condition.
inline std::atomic_uint32_t aimedWeapon=0;
inline std::atomic_uint32_t contextWeapon=0;
inline std::atomic<float> movementReduction=.6f;
inline bool isAiming(std::uint32_t weapon){return weapon&&aimedWeapon.load(std::memory_order_acquire)==weapon;}
}
