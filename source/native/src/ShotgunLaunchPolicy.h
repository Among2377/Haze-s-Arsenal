#pragma once
#include <cstdint>
#include "ShotAccounting.h"
#include "ShotgunPolicy.h"
namespace hazeShotgun {
// The player's approved count is immutable for this shell. NPCs use their
// weapon's base count and never inherit the player's perk state/receipt.
inline unsigned launchPellets(PelletCount base,bool player,const ufg::ShotReceipt& receipt,
    std::uint32_t weapon,std::uint32_t ammo) noexcept {
    if(!base.value||base.value>MaxPellets)return 0;
    if(!player)return base.value;
    return receipt.token&&receipt.weapon==weapon&&receipt.ammo==ammo&&
        !receipt.mismatch&&receipt.launches==0&&receipt.expected>=base.value&&
        receipt.expected<=MaxPellets?receipt.expected:0;
}
// The engine's crossbow graph must not bypass a shell's native transaction.
// A single authorized Weapon.Fire may expand once; sibling pellets call the
// original launcher directly and do not need another transaction or cartridge.
inline bool playerLaunchAllowed(bool ready,bool valid,std::uint32_t pending,
    bool authorized,std::uint32_t selectedWeapon,std::uint32_t selectedAmmo,
    std::uint32_t weapon,std::uint32_t ammo,const ufg::ShotReceipt& receipt) noexcept {
    return ready&&valid&&pending&&authorized&&weapon==selectedWeapon&&ammo==selectedAmmo&&
        receipt.token==pending&&receipt.weapon==weapon&&receipt.ammo==ammo&&
        receipt.expected>0&&!receipt.mismatch&&receipt.launches==0;
}
struct PlayerLaunchLease {
    std::uint64_t session=0;std::uint32_t weapon=0,token=0;
    bool claim(std::uint64_t epoch,std::uint32_t gun,std::uint32_t pending,bool eligible) noexcept {
        if(!eligible||!epoch||!gun||!pending||
            (session==epoch&&weapon==gun&&token==pending))return false;
        session=epoch;weapon=gun;token=pending;return true;
    }
};
}
