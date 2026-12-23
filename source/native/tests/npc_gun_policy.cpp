// N1: NPC gun AI rules (NpcGunPolicy.h).
#include "NpcGunPolicy.h"
#include "MuzzleWorldPoints.h"
#include <cstdio>
#include <limits>
#include <cstdlib>
static int failures = 0;
#define check(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)
using namespace hazeNpc;
int main() {
    const Spec ar{30, .1f, Action::automatic, Class::assault, 2.5f};
    const Spec mg{100, .08f, Action::automatic, Class::machineGun, 5.f};
    const Spec pistol{12, .05f, Action::semi, Class::pistol, 1.6f};
    const Spec bolt{5, 1.43f, Action::bolt, Class::sniper, 3.f};
    const Spec shotgun{8, .2f, Action::semi, Class::shotgun, 4.f};

    // cadence and bursts
    check(shotGap(ar) == .1f && shotGap(pistol) == .35f && shotGap(bolt) == 1.43f && shotGap(Spec{5, .5f, Action::bolt}) == 1.2f);
    check(burstLength(ar, 0) == 3 && burstLength(ar, .99f) == 5 && burstLength(mg, 0) == 5 && burstLength(mg, .99f) == 8);
    // pack clips are timed whole up to 12 s (Lever 11.03, BenelliM2 9.04, M249 Tc 7.73)
    check(clampPackReload(0) == 2.5f && clampPackReload(.1) == .8f && clampPackReload(11.03) == 11.03f && clampPackReload(20) == 12.f);
    check(clampPackPhase(0) == 0 && clampPackPhase(.1) == .3f && clampPackPhase(7.73) == 7.73f && clampPackPhase(20) == 12.f);
    {   Spec benelli{7, .25f, Action::semi, Class::shotgun, clampPackReload(9.04)}; Magazine m; m.init(benelli, 30); m.loaded = 0; m.start(benelli, Reload::empty);
        m.tick(6.5f); check(!m.complete(benelli, 30)); m.tick(2.6f); check(m.complete(benelli, 30) && m.loaded == 7); }
    check(clampReload(0) == 2.5f && clampReload(.1) == .8f && clampReload(20) == 6.f && clampReload(3.2) == 3.2f);
    check(engagement(Class::sniper).min == 512 && engagement(Class::shotgun).max == 1024 && engagement(Class::machineGun).max == 4096);

    {   // automatic: a 3-round burst then a pause
        Magazine m; m.init(ar, 100); check(m.loaded == 30 && m.canFire());
        m.fired(ar, 0, 0); check(m.cooldown == .1f); m.tick(.1f);
        m.fired(ar, 0, 0); m.tick(.1f);
        m.fired(ar, 0, 0); check(m.loaded == 27 && m.cooldown == .45f && !m.canFire());
        m.tick(.45f); check(m.canFire());
    }
    {   // semi / bolt never fire faster than the floor
        Magazine m; m.init(pistol, 40); m.fired(pistol, 0, 0); check(m.cooldown == .35f);
        Magazine b; b.init(bolt, 40); b.fired(bolt, 0, 0); check(b.cooldown == 1.43f && b.loaded == 4);
    }
    {   // rule 1: empty -> reload; rule 5: the table time; refill limited by the stock
        Magazine m; m.init(ar, 31); m.loaded = 0;
        check(m.wants(ar, 31, false) == Reload::empty && m.start());
        m.tick(2.4f); check(!m.complete(ar, 31)); m.tick(.1f); check(m.complete(ar, 31) && m.loaded == 30);
        m.loaded = 0; check(m.wants(ar, 3, false) == Reload::empty); m.start(); m.tick(3); check(m.complete(ar, 3) && m.loaded == 3);
        check(m.wants(ar, 3, true) == Reload::none);   // nothing more to load
        m.loaded = 0; check(m.wants(ar, 0, false) == Reload::none);   // dry: no reload, no free rounds
    }
    {   // rule 2: tactical only in a lull and at <= 1/3
        Magazine m; m.init(ar, 200); m.loaded = 11;
        check(m.wants(ar, 200, true) == Reload::none); m.loaded = 10;
        check(m.wants(ar, 200, false) == Reload::none && m.wants(ar, 200, true) == Reload::tactical);
        Lull l; l.see(false, 1.f); check(!l.now(false, false)); l.see(false, .5f); check(l.now(false, false));
        l.see(true, .05f); check(!l.now(false, false) && l.now(true, false) && l.now(false, true));
    }
    {   // rule 3: a cancel keeps the rounds and waits .5 s
        Magazine m; m.init(ar, 200); m.loaded = 4; m.start(); m.tick(1); m.cancel();
        check(!m.reloading && m.loaded == 4 && m.cooldown == cancelRetry && !m.canFire());
        m.tick(.5f); check(m.canFire());
    }
    {   // rule 4: combat end refills quietly; shotgun one action
        Magazine m; m.init(shotgun, 50); m.loaded = 1; m.start(); m.refill(shotgun, 50);
        check(m.loaded == 8 && !m.reloading && m.canFire());
        m.loaded = 0; m.start(); m.tick(4); check(m.complete(shotgun, 50) && m.loaded == 8);
    }
    // split guns - an empty reload, then the Charge clip once; a tactical reload plays the Tactical clip; others unchanged
    {
        Spec split = ar; split.reload = 2.f; split.charge = 1.2f; split.tacticalClip = 1.5f;
        Magazine m; m.init(split, 90); m.loaded = 0; check(m.start(split, Reload::empty));
        m.tick(2.f); check(!m.chargeDue()); m.tick(.15f); check(m.chargeDue() && !m.chargeDue());
        m.tick(1.f); check(!m.complete(split, 90)); m.tick(.3f); check(m.complete(split, 90) && m.loaded == 30 && m.chargeAt == 0);
        m.loaded = 5; check(m.start(split, Reload::tactical)); m.tick(1.55f); check(!m.chargeDue() && m.complete(split, 90));
        m.loaded = 0; m.start(split, Reload::empty); m.tick(2.2f); m.cancel(); check(!m.reloading && !m.chargeDue() && m.chargeAt == 0);
        Magazine plain; plain.init(ar, 90); plain.loaded = 0; plain.start(ar, Reload::empty); plain.tick(2.55f);
        check(!plain.chargeDue() && plain.complete(ar, 90));
        check(clampPhase(0) == 0 && clampPhase(.1) == .3f && clampPhase(9) == 4.f);
    }
    // bolt / pump guns cycle after a shot that leaves a round; none after the last round; a reload drops the cycle
    {
        Spec bolt2 = bolt; bolt2.cycle = 1.5f;
        Magazine m; m.init(bolt2, 40); m.fired(bolt2, 0, 0);
        check(m.loaded == 4 && m.cycling() && !m.cycleDue() && m.cooldown >= 1.62f && m.wants(bolt2, 40, true) == Reload::none);
        m.tick(.12f); check(m.cycleDue() && !m.cycleDue() && !m.cycleDone());
        m.tick(1.5f); check(!m.cycling() && m.cycleDone() && !m.cycleDone());
        m.loaded = 1; m.cooldown = 0; m.fired(bolt2, 0, 0); check(m.loaded == 0 && !m.cycling());
        m.loaded = 3; m.cooldown = 0; m.fired(bolt2, 0, 0); m.cancel(); check(!m.cycling() && !m.cycleDue());
        Magazine p; p.init(bolt, 40); p.fired(bolt, 0, 0); check(!p.cycling() && p.cooldown == 1.43f);
    }
    // a sniper settles .8-1.2 s on a new target / after losing it; other classes fire at once
    {
        Settle s; check(!s.ready(Class::sniper, 7, true, .05f, 0) && !s.ready(Class::sniper, 7, true, .7f, 0) && s.ready(Class::sniper, 7, true, .1f, 0));
        check(s.ready(Class::sniper, 7, true, .05f, .5f));               // same target: no new wait
        check(!s.ready(Class::sniper, 9, true, .05f, 1.f) && s.left > 1.1f);   // new target: 1.2 s
        s.ready(Class::sniper, 0, false, .05f, 0); check(!s.ready(Class::sniper, 9, true, .5f, 0));   // lost, then back: wait again
        Settle r; check(r.ready(Class::assault, 3, true, .05f, .9f) && aimTime(Class::dmr, 1) == 0);
    }
    // Archery 0 = 133 %, 50 = 100 %, 100 = 66 %; clamped outside 0-100
    check(fixAmmo(true, false, 3, 0) == AmmoFix::keep && fixAmmo(false, true, 0, 2) == AmmoFix::keep);
    check(fixAmmo(false, false, 3, 2) == AmmoFix::equipStandard && fixAmmo(true, false, 0, 2) == AmmoFix::equipSilver);
    check(fixAmmo(false, true, 4, 0) == AmmoFix::equipStandard && fixAmmo(false, false, 0, 0) == AmmoFix::dry && fixAmmo(true, true, 0, 0) == AmmoFix::dry);
    check(spreadFor(true, 2.f, .5f) == .5f && spreadFor(false, 2.f, .5f) == 2.f);
    check(spreadFor(true, 2.f, 9.f) == 5.f && spreadFor(false, -1.f, 1.f) == 0.f && spreadFor(true, 2.f, std::numeric_limits<float>::quiet_NaN()) == 1.f);
    check(archerySpread(50) == 1.f && archerySpread(0) > 1.329f && archerySpread(0) < 1.331f && archerySpread(-20) == archerySpread(0));
    check(archerySpread(100) > .659f && archerySpread(100) < .661f && archerySpread(150) == archerySpread(100));
    check(archerySpread(25) > 1.164f && archerySpread(25) < 1.166f && archerySpread(75) > .829f && archerySpread(75) < .831f);
    check(archeryDamage(0) == 1.f && archeryDamage(-5) == 1.f && archeryDamage(100) > 1.199f && archeryDamage(100) < 1.201f && archeryDamage(150) == archeryDamage(100));
    check(archeryDamage(50) > 1.099f && archeryDamage(50) < 1.101f && archeryDamage(std::numeric_limits<float>::quiet_NaN()) == 1.f);
    {   // ammunition ledger: counted, removed in one batch; infinite removes nothing
        Ledger l; l.stock = 40; Magazine m; m.init(ar, l.available(AmmoMode::real)); check(m.loaded == 30);
        for (int i = 0; i < 30; ++i) { m.fired(ar, 0, 0); m.cooldown = 0; l.shot(AmmoMode::real); }
        check(l.available(AmmoMode::real) == 10 && l.owed == 30);
        check(l.flush() == 30 && l.stock == 10 && l.owed == 0);
        l.shot(AmmoMode::infinite); check(l.owed == 0 && l.available(AmmoMode::infinite) == infiniteStock);
        l.owed = 5; l.reread(3); check(l.stock == 3 && l.owed == 3 && l.flush() == 3 && l.stock == 0);
        m.clampTo(l.available(AmmoMode::real)); check(m.loaded == 0 && !m.canFire());
    }
    {   // no implicit refill on a second init
        Magazine m; m.init(ar, 5); m.loaded = 2; m.init(ar, 100); check(m.loaded == 2);
    }
    // the MCM actor limit 8-64, default 24 (NaN = default)
    check(maxActorsDefault == 24 && clampActors(24) == 24 && clampActors(1) == 8 && clampActors(100) == 64 && clampActors(16.4f) == 16 && clampActors(16.6f) == 17);
    check(clampActors(std::numeric_limits<float>::quiet_NaN()) == 24 && !Spec{}.unloadAtReload);
    // V8: NPCs refused at the limit retry only into free slots
    check(retrySlots(20, 24, 24) == 0 && retrySlots(20, 24, 64) == 20 && retrySlots(20, 60, 64) == 4 && retrySlots(0, 1, 24) == 0 && retrySlots(5, 30, 24) == 0);
    {   // 13 core guns with two model files: each shape centre picks its own file (the minigun's files are .2 apart)
        check(hazeMuzzle::worldPoints.size() == 13 && hazeMuzzle::worldPoint14(0x1030) && !hazeMuzzle::worldPoint14(0x1000));
        for (const auto& p : hazeMuzzle::worldPoints) {
            if (p.local == 0x100C) continue;   // MP7: identical files
            check(hazeMuzzle::worldFile(p, p.worldKey[0], p.worldKey[1], p.worldKey[2]) && !hazeMuzzle::worldFile(p, p.heldKey[0], p.heldKey[1], p.heldKey[2]));
        }
    }
    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("npc_gun_policy ok\n");
    return 0;
}
