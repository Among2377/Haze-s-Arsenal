#include "SneakDamagePolicy.h"
#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>

using namespace haze::marksmanship;

static void near(float actual, float expected) {
    assert(std::abs(actual - expected) < .0002f);
}

struct Ranks {
    unsigned sicario = 0;
    unsigned quietShadow = 0;
    unsigned ghost = 0;
    unsigned loneWolf = 0;

    unsigned operator()(unsigned id) const {
        switch (id) {
        case 120: return sicario;
        case 132: return quietShadow;
        case 153: return ghost;
        case 155: return loneWolf;
        default: return 0;
        }
    }
};

static void quietShadowStacks() {
    constexpr std::array expectedFactors{1.25f, 1.37f, 1.5f};
    for (unsigned r = 1; r <= expectedFactors.size(); ++r) {
        for (float engine : {2.f, 3.f, 12.f}) {
            const float factor = expectedFactors[r - 1];
            const auto effect = sneakPerkEffect(WeaponClass::dmr, false, false, Ranks{.quietShadow = r});
            assert(effect.mode == SneakMode::multiply);
            near(effect.factor, factor);
            const float before = 40.f * engine * 1.33f * .6f;
            float damage = before;
            float multiplier = engine;
            SneakDamageAdjustment adjustment;
            assert(adjustment.apply(true, effect, damage, multiplier));
            near(damage, before * factor);
            near(multiplier, engine * factor);
            assert(!adjustment.apply(true, effect, damage, multiplier));
            near(damage, before * factor);
            near(multiplier, engine * factor);
        }
    }
}

static void ghostAndLoneWolfReplace() {
    constexpr std::array ghost{0.f, 1.25f, 1.75f, 2.33f};
    constexpr std::array loneWolf{0.f, .15f, .35f};
    for (unsigned g = 0; g < ghost.size(); ++g) {
        for (unsigned l = 0; l < loneWolf.size(); ++l) {
            for (const bool follower : {false, true}) {
                const auto effect = sneakPerkEffect(WeaponClass::sniper, false, follower,
                    Ranks{.ghost = g, .loneWolf = l});
                assert(effect.mode == SneakMode::replace);
                const float expected = 1.f + ghost[g] + (follower ? 0.f : loneWolf[l]);
                float damage = 120.f;
                float multiplier = 3.f;
                SneakDamageAdjustment adjustment;
                if (g || (l && !follower)) {
                    near(effect.factor, expected);
                    assert(adjustment.apply(true, effect, damage, multiplier));
                    near(damage, 40.f * expected);
                    near(multiplier, expected);
                } else {
                    assert(effect.factor == 0.f);
                    assert(!adjustment.apply(true, effect, damage, multiplier));
                    near(damage, 120.f);
                    near(multiplier, 3.f);
                }
            }
        }
    }
}

static void sicarioBodyAndHead() {
    constexpr std::array bodies{2.8f, 3.f, 3.22f};
    constexpr std::array heads{3.1f, 3.4f, 3.72f};
    for (unsigned r = 1; r <= bodies.size(); ++r) {
        const auto body = sneakPerkEffect(WeaponClass::pistol, false, true, Ranks{.sicario = r});
        const auto head = sneakPerkEffect(WeaponClass::pistol, true, true, Ranks{.sicario = r});
        near(body.factor, bodies[r - 1]);
        near(head.factor, heads[r - 1]);
        assert(body.mode == SneakMode::replace && head.mode == SneakMode::replace);
        for (float existing : {2.f, 3.f}) {
            const float base = 40.f;
            const float hitBeforeHaze = base * existing;
            constexpr float cif = 1.5f;
            constexpr float otherPerk = 1.25f;
            SneakDamageAdjustment immediate;
            float headDamage = hitBeforeHaze * cif;
            float headMultiplier = existing;
            assert(immediate.apply(true, head, headDamage, headMultiplier));
            headDamage *= otherPerk;
            near(headMultiplier, head.factor);

            SneakDamageAdjustment pending;
            float damage = hitBeforeHaze;
            float multiplier = existing;
            assert(pending.apply(true, body, damage, multiplier, head.factor));
            near(damage, base * body.factor);
            near(multiplier, body.factor);
            assert(pending.awaitingLocation());
            damage *= otherPerk * cif;
            assert(pending.resolveLocation(true, true, damage, multiplier));
            near(damage, base * otherPerk * cif * head.factor);
            near(damage, headDamage);
            near(multiplier, headMultiplier);
            assert(!pending.awaitingLocation());
            assert(!pending.resolveLocation(true, true, damage, multiplier));
            assert(!pending.apply(true, head, damage, multiplier));
            near(damage, headDamage);
        }
    }

    for (const bool sneak : {false, true}) {
        float damage = 120.f;
        float multiplier = 3.f;
        SneakDamageAdjustment pending;
        assert(pending.apply(true, {2.8f}, damage, multiplier, 3.1f));
        // Joined body consumes the pending head. A lost sneak flag also
        // consumes it without changing the already resolved damage.
        assert(!pending.resolveLocation(sneak, !sneak, damage, multiplier));
        assert(!pending.awaitingLocation());
        assert(!pending.resolveLocation(true, true, damage, multiplier));
        near(damage, 112.f);
        near(multiplier, 2.8f);
    }

    float damage = 80.f;
    float multiplier = 2.f;
    SneakDamageAdjustment changedOutsideHaze;
    assert(changedOutsideHaze.apply(true, {2.8f}, damage, multiplier, 3.1f));
    multiplier = 4.f;
    assert(!changedOutsideHaze.resolveLocation(true, true, damage, multiplier));
    near(damage, 112.f);
    near(multiplier, 4.f);
}

static void invalidAndUnqualifiedHits() {
    for (const auto weapon : {WeaponClass::none, WeaponClass::assault, WeaponClass::smg, WeaponClass::shotgun})
        assert(sneakPerkEffect(weapon, true, false, Ranks{1, 1, 1, 1}).factor == 0.f);
    for (const auto weapon : {WeaponClass::pistol, WeaponClass::dmr, WeaponClass::sniper}) {
        assert(sneakPerkEffect(weapon, true, false, Ranks{}).factor == 0.f);
        assert(sneakPerkEffect(weapon, true, false, Ranks{9, 9, 9, 9}).factor == 0.f);
    }
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    constexpr float inf = std::numeric_limits<float>::infinity();
    constexpr float max = std::numeric_limits<float>::max();
    for (auto mode : {SneakMode::multiply, SneakMode::replace}) {
        SneakDamageAdjustment adjustment;
        float damage = 80.f;
        float multiplier = 2.f;
        assert(!adjustment.apply(false, {1.25f, mode}, damage, multiplier));
        near(damage, 80.f);
        near(multiplier, 2.f);
        for (float bad : {0.f, -1.f, nan, inf}) {
            assert(!adjustment.apply(true, {bad, mode}, damage, multiplier));
            near(damage, 80.f);
            near(multiplier, 2.f);
        }
        for (float bad : {0.f, -1.f, nan, inf}) {
            multiplier = bad;
            assert(!adjustment.apply(true, {1.25f, mode}, damage, multiplier));
            near(damage, 80.f);
            assert(std::isnan(bad) ? std::isnan(multiplier) : multiplier == bad);
        }
        multiplier = .1f;
        for (float bad : {-1.f, nan, inf, max}) {
            damage = bad;
            assert(!adjustment.apply(true, {3.f, mode}, damage, multiplier));
            assert(std::isnan(bad) ? std::isnan(damage) : damage == bad);
            near(multiplier, .1f);
        }
        damage = 0.f;
        multiplier = 2.f;
        assert(adjustment.apply(true, {1.25f, mode}, damage, multiplier));
        near(damage, 0.f);
        near(multiplier, mode == SneakMode::multiply ? 2.5f : 1.25f);
    }
    SneakDamageAdjustment metadataBounds;
    float damage = 0.f;
    float multiplier = max;
    assert(!metadataBounds.apply(true, {2.f, SneakMode::multiply}, damage, multiplier));
    near(damage, 0.f);
    assert(multiplier == max);
    multiplier = std::numeric_limits<float>::denorm_min();
    assert(!metadataBounds.apply(true, {.25f, SneakMode::multiply}, damage, multiplier));
    assert(multiplier == std::numeric_limits<float>::denorm_min());
}

int main() {
    quietShadowStacks();
    ghostAndLoneWolfReplace();
    sicarioBodyAndHead();
    invalidAndUnqualifiedHits();
    std::cout << "PASS: Quiet Shadow multiplication, Ghost and Lone Wolf replacement, "
                 "Sicario body/head refinement, duplicate protection, and invalid-hit guards.\n";
}
