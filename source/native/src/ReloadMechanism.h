#pragma once
#include "ShotgunCatalog.h"
#include "GunTraits.h"
namespace ufg {
// Loading mechanism never changes caliber, firing mode, payload or perk class.
enum class ReloadMechanism { Magazine, ShellInsertion, Revolver };
inline constexpr ReloadMechanism reloadMechanism(unsigned local) {
    if(hazeGun::of(local).revolver)return ReloadMechanism::Revolver;   // gun table
    const auto shotgun=hazeShotgun::specification(local);
    return shotgun&&shotgun->reload==hazeShotgun::ReloadType::ShellByShell?
        ReloadMechanism::ShellInsertion:ReloadMechanism::Magazine;
}
inline constexpr bool individualRounds(unsigned local) {
    return reloadMechanism(local)!=ReloadMechanism::Magazine;
}
inline constexpr bool revolver(unsigned local) {
    return reloadMechanism(local)==ReloadMechanism::Revolver;
}
}
