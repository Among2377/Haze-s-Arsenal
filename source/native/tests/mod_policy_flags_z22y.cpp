// the fo4_magazine_motion look flag (ModPolicy field / name / flag apply).
#include "../src/ModPolicy.h"
#include "../src/BallisticPolicy.h"
#include "../src/InstanceClassPolicy.h"
#include <cassert>
#include <cmath>
#include <iostream>
int main() {
    using namespace hazeMods;
    const auto f = fieldFrom("fo4_magazine_motion");
    assert(f && *f == Field::fo4MagazineMotion && opFrom("flag") && *opFrom("flag") == Op::flag);
    assert(fieldFrom("charge_in_reload") && *fieldFrom("charge_in_reload") == Field::chargeInReload);   // the neighbours keep their ids
    assert(fieldFrom("charge_after_reload") && *fieldFrom("charge_after_reload") == Field::chargeAfterReload);
    assert(static_cast<std::size_t>(Field::chargeAfterReload) + 8 == fieldCount);   // projectile_speed,: + recoil_horizontal,: + ads_stamina,: + spinup
    // muzzle_flash - a plain percent field (-80 = x0.2, -100 = no flash), the last field
    assert(fieldFrom("muzzle_flash") && *fieldFrom("muzzle_flash") == Field::muzzleFlash && static_cast<std::size_t>(Field::muzzleFlash) + 7 == fieldCount);
    {
        Modifiers m; assert(m.multiplier(Field::muzzleFlash) == 1.f);
        assert(addEffects(m, {Effect{Field::muzzleFlash, Op::pct, -80.f}}) && std::fabs(m.multiplier(Field::muzzleFlash) - .2f) < 1e-6f);
        assert(addEffects(m, {Effect{Field::muzzleFlash, Op::pct, -40.f}}) && m.multiplier(Field::muzzleFlash) == 0.f);   // stacked: clamped at 0
    }
    // projectile_speed - the last field; the shot scale = gun x parts, 0.25..4
    assert(fieldFrom("projectile_speed") && *fieldFrom("projectile_speed") == Field::projectileSpeed && static_cast<std::size_t>(Field::projectileSpeed) + 6 == fieldCount);
    {
        Modifiers m; assert(m.multiplier(Field::projectileSpeed) == 1.f && ufg::projectileSpeedScale(1.f, m.multiplier(Field::projectileSpeed)) == 1.f);
        assert(addEffects(m, {Effect{Field::projectileSpeed, Op::pct, 50.f}}) && std::fabs(m.multiplier(Field::projectileSpeed) - 1.5f) < 1e-6f);
        assert(std::fabs(ufg::projectileSpeedScale(2.f, m.multiplier(Field::projectileSpeed)) - 3.f) < 1e-6f);
        assert(ufg::projectileSpeedScale(3.f, 2.f) == 4.f && ufg::projectileSpeedScale(.5f, .25f) == .25f);
        assert(ufg::projectileSpeedScale(std::nanf(""), 1.f) == 1.f && ufg::projectileSpeedScale(-1.f, 1.5f) == 1.5f && ufg::projectileSpeedScale(1.f, std::nanf("")) == 1.f);
        assert(ufg::GunTuning{}.projectileSpeed == 1.f && ufg::GunTuning{}.equipMove == 0.f);
    }
    // recoil_horizontal - the last field; vertical = multiplier(recoil), horizontal = recoil tier x recoil_horizontal parts
    assert(fieldFrom("recoil_horizontal") && *fieldFrom("recoil_horizontal") == Field::recoilHorizontal && static_cast<std::size_t>(Field::recoilHorizontal) + 5 == fieldCount);
    // ads_stamina - a plain percent (CS5 Marksman's Stock -5 = x0.95)
    assert(fieldFrom("ads_stamina") && *fieldFrom("ads_stamina") == Field::adsStamina && static_cast<std::size_t>(Field::adsStamina) + 4 == fieldCount);
    // spinup - the last field, an instance set of 0-10 s (0 = no spin-up); two values refuse the combination
    assert(fieldFrom("spinup") && *fieldFrom("spinup") == Field::spinup && static_cast<std::size_t>(Field::spinup) + 3 == fieldCount && instanceField(Field::spinup));
    // pose - the last field (instance set long); the same value twice is accepted, another refused (R6-1)
    assert(fieldFrom("pose") && *fieldFrom("pose") == Field::pose && static_cast<std::size_t>(Field::pose) + 2 == fieldCount && instanceField(Field::pose));
    // ammo - the last field (instance set: a class name); the same value twice accepted, another refused
    assert(fieldFrom("ammo") && *fieldFrom("ammo") == Field::ammo && static_cast<std::size_t>(Field::ammo) + 1 == fieldCount && instanceField(Field::ammo));
    {
        assert(fieldEffect(Field::ammo, Op::set, "pistol") && fieldEffect(Field::ammo, Op::set, "pistol")->value == 2.f && !fieldEffect(Field::ammo, Op::set, "x") && !fieldEffect(Field::ammo, Op::pct, "1"));
        Modifiers m; assert(addEffects(m, {Effect{Field::cls, Op::set, 1.f}, Effect{Field::ammo, Op::set, 2.f}}) && m.cls && *m.cls == 1 && m.ammo && *m.ammo == 2);
        assert(addEffects(m, {Effect{Field::ammo, Op::set, 2.f}}) && !addEffects(m, {Effect{Field::ammo, Op::set, 3.f}}));
    }
    {
        assert(fieldEffect(Field::pose, Op::set, "long") && fieldEffect(Field::pose, Op::set, "long")->value == 0.f && !fieldEffect(Field::pose, Op::set, "x") && !fieldEffect(Field::pose, Op::pct, "1"));
        Modifiers m; assert(addEffects(m, {Effect{Field::pose, Op::set, 0.f}}) && m.pose && *m.pose == poseLong && addEffects(m, {Effect{Field::pose, Op::set, 0.f}}));
        assert(addEffects(m, {Effect{Field::cls, Op::set, 1.f}}) && addEffects(m, {Effect{Field::cls, Op::set, 1.f}}) && !addEffects(m, {Effect{Field::cls, Op::set, 2.f}}));
        assert(hazeInstance::postureClass(std::uint8_t{1}, 2, false) == 2 && hazeInstance::postureClass(std::uint8_t{1}, 2, true) == 1 &&
               hazeInstance::postureClass(std::nullopt, 2, true) == 1 && hazeInstance::postureClass(std::uint8_t{3}, 0, false) == 3 && hazeInstance::postureClass(std::nullopt, 0, false) == 0);
    }
    {
        assert(fieldEffect(Field::spinup, Op::set, "0") && fieldEffect(Field::spinup, Op::set, "0")->value == 0.f);
        assert(fieldEffect(Field::spinup, Op::set, "1.5") && !fieldEffect(Field::spinup, Op::set, "11") && !fieldEffect(Field::spinup, Op::set, "-1"));
        assert(!fieldEffect(Field::spinup, Op::pct, "10") && !fieldEffect(Field::spinup, Op::set, "x"));
        Modifiers m; assert(!m.spinup && addEffects(m, {Effect{Field::spinup, Op::set, 0.f}}) && m.spinup && *m.spinup == 0.f);
        assert(addEffects(m, {Effect{Field::spinup, Op::set, 0.f}}) && !addEffects(m, {Effect{Field::spinup, Op::set, 1.f}}) && m.multiplier(Field::spinup) == 1.f);   // the same value again
    }
    {
        Modifiers m; assert(m.multiplier(Field::adsStamina) == 1.f);
        assert(addEffects(m, {Effect{Field::adsStamina, Op::pct, -5.f}}) && std::fabs(m.multiplier(Field::adsStamina) - .95f) < 1e-6f);
    }
    {
        Modifiers m; assert(m.horizontalRecoil() == 1.f);
        assert(addEffects(m, {Effect{Field::recoil, Op::pct, -20.f}}) && std::fabs(m.multiplier(Field::recoil) - .8f) < 1e-6f && m.horizontalRecoil() == 1.f);
        assert(addEffects(m, {Effect{Field::recoilHorizontal, Op::pct, -50.f}}) && std::fabs(m.horizontalRecoil() - .5f) < 1e-6f && std::fabs(m.multiplier(Field::recoil) - .8f) < 1e-6f);
        m.tier[static_cast<std::size_t>(Field::recoil)] = .9f;   // a recoil upgrade scales both (unchanged)
        assert(std::fabs(m.multiplier(Field::recoil) - .72f) < 1e-6f && std::fabs(m.horizontalRecoil() - .45f) < 1e-6f);
        Modifiers same; addEffects(same, {Effect{Field::recoil, Op::pct, -5.f}, Effect{Field::recoilHorizontal, Op::pct, -5.f}});   // migrated part
        assert(std::fabs(same.multiplier(Field::recoil) - same.horizontalRecoil()) < 1e-6f);
    }
    std::cout << "PASS mod_policy_flags_z22y\n";
    return 0;
}
