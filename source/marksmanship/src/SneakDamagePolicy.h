#pragma once
#include "PerkPolicy.h"
#include "PerkValues.h"
#include <cmath>
#include <limits>

namespace haze::marksmanship {
enum class SneakMode { multiply, replace };

struct SneakPerkEffect {
    float factor = 0.f;
    SneakMode mode = SneakMode::replace;
};

// Construct one Haze factor using the rank tables and the existing additive
// Sicario head and Lone Wolf solo bonuses.
template<class Rank>
SneakPerkEffect sneakPerkEffect(WeaponClass weapon, bool head, bool hasFollower, Rank rank) {
    switch (weapon) {
    case WeaponClass::pistol: {
        const auto sicario = rank(120);
        if (!sicario || sicario > hazePerkValues::p120_sneakMultiplier.size()) return {};
        return {1.f + rankValue(sicario, hazePerkValues::p120_sneakMultiplier) +
            (head ? rankValue(sicario, hazePerkValues::p120_headBonus) : 0.f)};
    }
    case WeaponClass::dmr:
        return {rankValue(rank(132), hazePerkValues::p132_sneakMultiplier), SneakMode::multiply};
    case WeaponClass::sniper: {
        const auto ghost = rank(153);
        const auto loneWolf = hasFollower ? 0u : rank(155);
        if ((!ghost || ghost > hazePerkValues::p153_sneakDamage.size()) &&
            (!loneWolf || loneWolf > hazePerkValues::p155_sneakDamage.size())) return {};
        return {1.f + rankValue(ghost, hazePerkValues::p153_sneakDamage) +
            rankValue(loneWolf, hazePerkValues::p155_sneakDamage)};
    }
    default:
        return {};
    }
}

// One adjustment per open hit. HitData.totalDamage includes the resolved
// sneak layer in bonusHealthDamageMult (0x70). sneakAttackBonus (0x6C)
// contains the engine setting parameter and is independent of this layer.
class SneakDamageAdjustment {
    float originalMultiplier = 0.f;
    float appliedFactor = 0.f;
    float pendingHeadFactor = 0.f;
    SneakMode appliedMode = SneakMode::replace;

    static bool validMultiplier(float value) {
        return std::isfinite(value) && value > 0.f;
    }

    static double effectiveMultiplier(SneakMode mode, float before, float factor) {
        return mode == SneakMode::multiply ? static_cast<double>(before) * factor : factor;
    }

    static bool commit(float& totalDamage, float& resolvedMultiplier,
                       double adjustedDamage, double adjustedMultiplier) {
        constexpr double limit = std::numeric_limits<float>::max();
        if (!std::isfinite(adjustedDamage) || adjustedDamage < 0. || adjustedDamage > limit ||
            !std::isfinite(adjustedMultiplier) || adjustedMultiplier <= 0. || adjustedMultiplier > limit)
            return false;
        const auto multiplier = static_cast<float>(adjustedMultiplier);
        if (!validMultiplier(multiplier)) return false;
        totalDamage = static_cast<float>(adjustedDamage);
        resolvedMultiplier = multiplier;
        return true;
    }

public:
    bool apply(bool sneakHit, SneakPerkEffect effect, float& totalDamage,
               float& resolvedMultiplier, float headFactor = 0.f) {
        const auto [factor, mode] = effect;
        if (!sneakHit || appliedFactor > 0.f || !validMultiplier(factor) ||
            !validMultiplier(resolvedMultiplier)) return false;
        const float before = resolvedMultiplier;
        const double scaled = static_cast<double>(totalDamage) * factor;
        if (!commit(totalDamage, resolvedMultiplier,
                    mode == SneakMode::multiply ? scaled : scaled / before,
                    effectiveMultiplier(mode, before, factor))) return false;
        originalMultiplier = before;
        appliedFactor = factor;
        appliedMode = mode;
        if (validMultiplier(headFactor)) pendingHeadFactor = headFactor;
        return true;
    }

    bool awaitingLocation() const { return pendingHeadFactor > 0.f; }

    bool resolveLocation(bool sneakHit, bool head, float& totalDamage, float& resolvedMultiplier) {
        if (!awaitingLocation()) return false;
        const float headFactor = pendingHeadFactor;
        pendingHeadFactor = 0.f;
        if (!sneakHit || !head) return false;

        // A joined CIF callback can add a location factor between stages.
        // Refine only the already applied Haze factor, using the same original
        // multiplier for the final metadata. Preserve intervening damage stages.
        const auto expected = static_cast<float>(effectiveMultiplier(appliedMode, originalMultiplier, appliedFactor));
        if (resolvedMultiplier != expected) return false;
        if (!commit(totalDamage, resolvedMultiplier,
                    static_cast<double>(totalDamage) * headFactor / appliedFactor,
                    effectiveMultiplier(appliedMode, originalMultiplier, headFactor))) return false;
        appliedFactor = headFactor;
        return true;
    }
};
}
