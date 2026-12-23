#pragma once
#include "ShotgunPolicy.h"
#include "GunTraits.h"

namespace hazeShotgun {
// User-approved pellets/falloff starts:; spread, falloff ends/minima and per-pellet damage unchanged. AMMO adds 1.
// Each weapon owns its spread/falloff; action and reload stay independent.
inline constexpr ShotgunSpec aa12{
    ActionType::Automatic,ReloadType::DetachableMagazine,{12},{5},{5},
    {feet(30),feet(80),{0.4}},{.4}};
inline constexpr ShotgunSpec rem870{
    ActionType::Pump,ReloadType::ShellByShell,{7},{3.5},{3.5},
    {feet(40),feet(80),{0.5}},{.4}};
inline constexpr ShotgunSpec sawed{
    ActionType::Automatic,ReloadType::ShellByShell,{12},{5},{5},
    {feet(30),feet(80),{0.4}},{.4}};
inline constexpr ShotgunSpec saiga{
    ActionType::Automatic,ReloadType::DetachableMagazine,{9},{5},{4},
    {feet(30),feet(80),{0.4}},{.4}};
inline constexpr ShotgunSpec doubleBarrel{
    ActionType::Automatic,ReloadType::ShellByShell,{9},{4},{4},
    {feet(35),feet(80),{0.4}},{.4}};
inline constexpr ShotgunSpec m1014{
    ActionType::Automatic,ReloadType::ShellByShell,{8},{4},{4},
    {feet(35),feet(80),{0.4}},{.4}};
inline constexpr ShotgunSpec winchester{
    ActionType::Pump,ReloadType::ShellByShell,{10},{4},{4},
    {feet(40),feet(80),{0.5}},{.4}};
// R9 (D13, A): the warhead of an instance converted to the shotgun class = the M1014 values (pellets 8, AMMO
// adds 1; 4 x 4 degrees; 35 -> 80 ft, minimum 0.4; xp 0.4). Only the warhead is used - action / reload stay the gun's.
inline constexpr ShotgunSpec classWarhead{
    ActionType::SemiAutomatic,ReloadType::DetachableMagazine,{8},{4},{4},
    {feet(35),feet(80),{0.4}},{.4}};
inline constexpr const ShotgunSpec* specification(unsigned local) noexcept {
    // the gun table names each shotgun's specification.
    switch(hazeGun::of(local).shotgun){
    case hazeGun::Shotgun::aa12:return &aa12;case hazeGun::Shotgun::rem870:return &rem870;case hazeGun::Shotgun::sawed:return &sawed;
    case hazeGun::Shotgun::m1014:return &m1014;case hazeGun::Shotgun::winchester:return &winchester;case hazeGun::Shotgun::saiga:return &saiga;
    case hazeGun::Shotgun::doubleBarrel:return &doubleBarrel;default:return nullptr;
    }
}
inline constexpr bool isPump(unsigned local) noexcept {
    const auto s=specification(local);return s&&s->action==ActionType::Pump;
}
}
