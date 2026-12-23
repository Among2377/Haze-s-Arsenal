#pragma once
#include <algorithm>
#include <cstdint>
#include "ChargeClips.h"
#include "PistolChargeClips.h"
#include "BoltInsertClips.h"
// step 4c: a round stays in the chamber.
//  - A closed-bolt gun with a detachable magazine keeps one round when its magazine comes out with rounds left
//    (the chamber holds a live round only when no bolt/pump action is owed).
//  - A reload that ends with that round in the chamber fills the gun to capacity + 1.
//  - Open-bolt guns (Uzi, AA12, PPSh-41, M249 SAW) fire from an open bolt and keep nothing. Internal magazines
//    (Mosin Nagant, Hunting Rifle), tubes and shell loading (shotguns, Winchester), revolvers, the DC-15A and the
//    Minigun are not detachable-magazine guns and keep the old rule.
// Deleted guns (gun_table status "removed": M4 Spec-Ops Suppressed, L118A2 Suppressed, UMP45 Suppressed; no WEAP record)
// keep only their reserved native slots and are listed nowhere here.
// Pure: also the test target.
namespace hazeChamber {
inline constexpr std::uint32_t closedBolt[]{
    0x000801,  // HK416
    0x001000,  // M4A1
    0x001003,  // P90
    0x001004,  // AK47
    0x001005,  // L118A2
    0x001007,  // Colt M1911
    0x001008,  // Beretta 92FS
    0x001009,  // Glock 19
    0x00100A,  // Mk.14 EBR
    0x00100B,  // MP5
    0x00100C,  // MP7
    0x00100D,  // M16A1
    0x00100E,  // HK G28
    0x00100F,  // VSS
    0x001010,  // SVD-63
    0x001015,  // ACR
    0x001016,  // AK74
    0x001017,  // Barrett 50 Cal
    0x00101F,  // Mk.16 SCAR-L
    0x001020,  // Mk.17 SCAR-H
    0x001022,  // G3SG1
    0x001023,  // AUG A3
    0x001024,  // Saiga-12
    0x001026,  // KRISS Vector
    0x001027,  // G36A1
    0x001028,  // Desert Eagle
    0x00102B,  // UMP45
    0x00102C,  // SSG-08
    0x00102D,  // M16A4
    0x00102F,  // wz. 96C Beryl
    0x001031,  // Colt M1911 Akimbo (each pistol)
};
inline constexpr std::uint32_t openBolt[]{0x001013, 0x00101A, 0x001029, 0x00102E};  // Uzi, AA12, PPSh-41, M249 SAW
// 1 = this gun can hold a round in the chamber beyond its magazine capacity.
[[nodiscard]] constexpr int rounds(std::uint32_t local) {
    for (auto id : closedBolt) if (id == local) return 1;
    return 0;
}
// step 5: magazine insert and charging handle are separate actions.
inline constexpr std::uint32_t boltAction[]{0x001005, 0x00102C};   // L118A2, SSG-08
inline constexpr std::uint32_t chargeShotgunId = 0x00101D;                     // M1014: AR charging handle after an empty-tube load
[[nodiscard]] constexpr bool bolt(std::uint32_t local) { for (auto id : boltAction) if (id == local) return true; return false; }
[[nodiscard]] constexpr bool chargeShotgun(std::uint32_t local) { return local == chargeShotgunId; }
// Has Tactical (magazine only) and Charge (handle / slide only) clips: rifles and, since step 5b, pistols.
[[nodiscard]] constexpr bool clipSplit(std::uint32_t local) { return hazeChargeClips::rifle(local) || hazeChargeClips::pistol(local); }
// Racks a charging handle / slide in the cycle phase (its Charge clips exist).
[[nodiscard]] constexpr bool chargeAction(std::uint32_t local) { return clipSplit(local) || chargeShotgun(local); }
// Magazine reloads that tell a chambered round from an empty gun.
[[nodiscard]] constexpr bool split(std::uint32_t local) { return clipSplit(local) || bolt(local); }
enum class Reload { normal, tactical, empty };
// openSplit = an open-bolt pack gun with CHAMBER open|handle / slide - split without a chamber round
// (rounds left: the bolt is back, insert only; empty: the full reload with its charge).
[[nodiscard]] constexpr Reload kind(bool splitGun, int chamber, int loaded, bool actionOwed, bool openSplit = false) {
    if (!splitGun || (chamber <= 0 && !openSplit)) return Reload::normal;
    return loaded > 0 && !actionOwed ? Reload::tactical : Reload::empty;
}
// A reload cancelled after the new magazine is seated (HazeMagVisualIn).
struct Seated { int loaded = 0; bool owed = false; };
// chamber: the gun's chamber rounds (0 = open bolt - a tactical cancel keeps only the magazine).
[[nodiscard]] constexpr Seated afterSeatedCancel(Reload k, bool charged, int capacity, int available, int chamber = 1) {
    const int cap = std::max(0, capacity), have = std::max(0, available);
    if (k == Reload::tactical) return {std::min(cap + std::clamp(chamber, 0, 1), have), false};
    return {std::min(cap, have), !charged && std::min(cap, have) > 0};
}
// is a BOLTHOLD gun's bolt locked back now? No round in the gun, or an action still
// owed (a seated full magazine does not close it), or an empty-kind reload whose charge is not proved. A tactical reload
// keeps the closed bolt; a separate cycle keeps it open until its completion clears the owed action.
[[nodiscard]] constexpr bool boltHeld(int loaded, bool needsCycle, bool reloading, bool cycling, bool emptyReload, bool charged) {
    if (reloading && !cycling) return emptyReload && !charged;
    return loaded <= 0 || needsCycle;
}
// is a BOLTCOCK (open-bolt) gun's bolt resting back - cocked, ready to fire? Rounds in
// the gun and no charge owed. In a magazine reload: an empty-kind reload is closed until its charge is proved; otherwise it
// keeps what the gun had (rounds left = back). The last round fired = closed (the bolt ran forward on the empty chamber).
[[nodiscard]] constexpr bool boltCocked(int loaded, bool needsCycle, bool reloading, bool cycling, bool emptyReload, bool charged) {
    if (reloading && !cycling) return emptyReload ? charged : loaded > 0;
    return loaded > 0 && !needsCycle;
}
// The reload key racks an owed handle / bolt instead of starting a magazine reload.
[[nodiscard]] constexpr bool reloadKeyRacks(std::uint32_t local, int loaded, int capacity) {
    return loaded > 0 && (clipSplit(local) || ((bolt(local) || chargeShotgun(local)) && loaded >= capacity));
}
// Clip lengths [first person][sneak] of this gun's Tactical / Charge sets (the M1014 uses the rifles' AR charge).
[[nodiscard]] constexpr hazeChargeClips::Length tacticalLength(std::uint32_t local, bool firstPerson, bool sneak) {
    if (hazeChargeClips::boltInsertClip(local)) return hazeChargeClips::boltTactical[firstPerson][sneak];
    return hazeChargeClips::pistol(local) ? hazeChargeClips::pistolTactical[firstPerson][sneak] : hazeChargeClips::tactical[firstPerson][sneak];
}
[[nodiscard]] constexpr hazeChargeClips::Length chargeLength(std::uint32_t local, bool firstPerson, bool sneak) {
    return hazeChargeClips::pistol(local) ? hazeChargeClips::pistolCharge[firstPerson][sneak] : hazeChargeClips::charge[firstPerson][sneak];
}
// Plays the Tactical (insert-only) set: a chambered reload of a split gun, and every reload of a magazine bolt-action
// rifle (step 5c: its bolt is a separate action, worked next when owed).
[[nodiscard]] constexpr bool insertOnly(std::uint32_t local, Reload k) {
    return (k == Reload::tactical && clipSplit(local)) || (k != Reload::normal && hazeChargeClips::boltInsertClip(local));
}
// Rounds left in the gun when its magazine comes out.
[[nodiscard]] constexpr int afterMagazineOut(int loaded, int chamber, bool actionOwed) {
    return loaded > 0 && chamber > 0 && !actionOwed ? 1 : 0;
}

// P3: the same rules for one gun as a value, so a gun pack gun can carry its own (CHAMBER / CLIP lines);
// a core gun's traits are exactly its id-table answers above (tests/gun_pack.cpp checks every core gun).
struct Traits {
    int rounds = 0;                 // chamber rounds beyond the magazine
    bool clipSplit = false;         // Tactical (insert only) + Charge (handle / slide) clips
    bool bolt = false;              // bolt action: worked after every shot, empty reload owes the bolt
    bool boltInsertClip = false;    // bolt action with an insert-only magazine clip
    bool chargeShotgun = false;     // tube shotgun: charging handle before the first shot after an empty load
    bool slide = false;             // the charge is a pistol slide (sound), else a charging handle
    bool openSplit = false;         // open bolt (no chamber round) with the Tactical / Charge split
    hazeChargeClips::Length tactical[2][2]{}, charge[2][2]{};   // [first person][sneak]
};
[[nodiscard]] constexpr Traits traits(std::uint32_t local) {
    Traits t;
    t.rounds = rounds(local); t.clipSplit = clipSplit(local); t.bolt = bolt(local); t.boltInsertClip = hazeChargeClips::boltInsertClip(local);
    t.chargeShotgun = chargeShotgun(local); t.slide = hazeChargeClips::pistol(local);
    for (int fp = 0; fp < 2; ++fp) for (int s = 0; s < 2; ++s) { t.tactical[fp][s] = tacticalLength(local, fp, s); t.charge[fp][s] = chargeLength(local, fp, s); }
    return t;
}
[[nodiscard]] constexpr int rounds(const Traits& t) { return t.rounds; }
[[nodiscard]] constexpr bool bolt(const Traits& t) { return t.bolt; }
[[nodiscard]] constexpr bool chargeShotgun(const Traits& t) { return t.chargeShotgun; }
[[nodiscard]] constexpr bool chargeAction(const Traits& t) { return t.clipSplit || t.chargeShotgun; }
[[nodiscard]] constexpr bool split(const Traits& t) { return t.clipSplit || t.bolt; }
[[nodiscard]] constexpr bool openSplit(const Traits& t) { return t.openSplit; }
[[nodiscard]] constexpr bool reloadKeyRacks(const Traits& t, int loaded, int capacity) {
    return loaded > 0 && (t.clipSplit || ((t.bolt || t.chargeShotgun) && loaded >= capacity));
}
[[nodiscard]] constexpr hazeChargeClips::Length tacticalLength(const Traits& t, bool firstPerson, bool sneak) { return t.tactical[firstPerson][sneak]; }
[[nodiscard]] constexpr hazeChargeClips::Length chargeLength(const Traits& t, bool firstPerson, bool sneak) { return t.charge[firstPerson][sneak]; }
// a shot fired while aiming normally holds the owed bolt / pump / lever until ADS ends or a fresh
// click. MCM [Cycle] bAutoAfterShot (default off) starts it right after the shot instead.
[[nodiscard]] constexpr bool holdCycleAfterAimedShot(bool owed, bool aiming, bool cyclingWeapon, bool autoAfterShot) {
    return owed && aiming && cyclingWeapon && !autoAfterShot;
}
[[nodiscard]] constexpr bool insertOnly(const Traits& t, Reload k) {
    return (k == Reload::tactical && t.clipSplit) || (k != Reload::normal && t.boltInsertClip);
}
}
