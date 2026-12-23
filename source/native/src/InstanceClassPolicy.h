#pragma once
// (v4, phase 3: R4 / R5 / R6): pure rules of an instance whose gun class is set by a
// part / look (`class set <name>`, R2). Class numbering = cal (0 assault, 1 smg, 2 pistol, 3 dmr, 4 sniper, 5 shotgun).
//  R4: the effective class = the instance class when set, else the gun's own.
//  R5: the ammunition class of a class-changed instance = that class (its standard / silver ammo and caliber keyword).
//  R6: distance falloff base = the class default when the class changed, else the gun's own table (none for DMR /
//     sniper); falloff parts (falloff_start / falloff_end pct, falloff_min add) work only over a base; ranges clamped.
#include "ShotgunPolicy.h"
#include <cstdint>
#include <optional>

namespace hazeInstance {
inline constexpr unsigned classCount = 6;
constexpr unsigned effectiveClass(std::optional<std::uint8_t> instanceClass, unsigned own) {
    return instanceClass && *instanceClass < classCount ? *instanceClass : own;
}
// the class the posture rules use. A pistol frame keeps the pistol posture (G18C set to smg: SMG
// perks, one-handed pistol pose) unless a look sets pose long (Micro Roni kit: the instance class; a pistol class = SMG).
inline constexpr unsigned pistolClass = 2, smgClass = 1;
constexpr unsigned postureClass(std::optional<std::uint8_t> instanceClass, unsigned own, bool longPose) {
    const unsigned eff = effectiveClass(instanceClass, own);
    if (own == pistolClass && !longPose) return own;
    return longPose && eff == pistolClass ? smgClass : eff;
}
constexpr bool classChanged(std::optional<std::uint8_t> instanceClass, unsigned own) {
    return instanceClass && *instanceClass < classCount && *instanceClass != own;
}
// R6: the class defaults taken from the core table (assault 100 -> 150 ft, minimum 0.7; smg / pistol 0.5; DMR / sniper
// none). The shotgun class has no bullet falloff: its pellets use the warhead's.
inline std::optional<hazeShotgun::FalloffSpec> classFalloff(unsigned cls) {
    using hazeShotgun::feet;
    if (cls == 0) return hazeShotgun::FalloffSpec{feet(100), feet(150), {0.7}};
    if (cls == 1 || cls == 2) return hazeShotgun::FalloffSpec{feet(100), feet(150), {0.5}};
    return std::nullopt;
}
// R6: parts over a base. No base = no falloff (the parts do nothing - D6 "해당 없음"). start >= 0, end > start, minimum 0-1.
inline std::optional<hazeShotgun::FalloffSpec> withParts(const std::optional<hazeShotgun::FalloffSpec>& base, float startPct, float endPct, float minAdd) {
    if (!base) return std::nullopt;
    hazeShotgun::FalloffSpec f = *base;
    const auto scale = [](double v, float pct) { return std::isfinite(pct) ? v * std::max(0.0, 1.0 + pct / 100.0) : v; };
    f.start.value = std::max(0.0, scale(f.start.value, startPct));
    f.end.value = scale(f.end.value, endPct);
    if (!(f.end.value > f.start.value)) f.end.value = f.start.value + 1.0;   // one world unit past the start
    f.minimum.value = std::clamp(f.minimum.value + (std::isfinite(minAdd) ? minAdd : 0.f), 0.0, 1.0);
    return f;
}
// Do the parts change any falloff value?
constexpr bool partsTouchFalloff(float startPct, float endPct, float minAdd) { return startPct != 0.f || endPct != 0.f || minAdd != 0.f; }
}
