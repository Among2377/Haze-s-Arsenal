#pragma once
// N1: NPC gun AI - pure rules, no game types (tests/npc_gun_policy.cpp).
// Vanilla AI keeps movement, targeting, aim and line of sight; Haze decides only when a shot may leave, how many rounds the
// magazine holds, when it reloads and how much ammunition is spent. Every value comes from the gun table row of the held gun.
#include <algorithm>
#include <cstdint>
namespace hazeNpc {
enum class Action : std::uint8_t { automatic, semi, bolt };
// Class numbering = the gun table class (cal): assault, smg, pistol, dmr, sniper, shotgun; machine gun = an assault MG.
enum class Class : std::uint8_t { assault, smg, pistol, dmr, sniper, shotgun, machineGun };
struct Range { float min, max; };
// Engagement range in game units (1 unit ~ 1.43 cm). Outside it the NPC holds fire; vanilla AI keeps moving it.
constexpr Range engagement(Class c) {
    switch (c) {
    case Class::smg: return {64.f, 2048.f};
    case Class::pistol: return {64.f, 1800.f};
    case Class::dmr: return {256.f, 6000.f};
    case Class::sniper: return {512.f, 8000.f};
    case Class::shotgun: return {0.f, 1024.f};
    default: return {128.f, 4096.f};   // assault, machine gun
    }
}
struct Spec {
    int capacity = 30;
    float interval = .1f;   // table shot interval (shotInterval(row, 600))
    Action action = Action::automatic;
    Class cls = Class::assault;
    float reload = 2.5f;    // table reload length (third person), one action for shotguns too
    // the gun's own split, like the player's - a charging-handle / slide gun works the handle
    // (Charge set) after an empty reload; a split gun's tactical reload plays the insert-only Tactical set.
    float charge = 0;       // third-person Charge clip after an empty reload (0 = none)
    float tacticalClip = 0; // third-person Tactical clip of a tactical reload (0 = the full reload)
    // bolt / lever / pump guns work the
    // action after every shot that leaves a round (OAR rank 4 = the gun's Cycle / Pump set), like the player's.
    float cycle = 0;        // third-person cycle clip (0 = none)
    unsigned ammoClass = 99;   // the gun's ammunition class (core / pack row cal); 99 = unknown (last: aggregate tests)
    bool unloadAtReload = false;   // revolver / break action - the cases leave at the reload (CasingPolicy timing), NPC casings
};
constexpr float clampPhase(double seconds) { return seconds > 0 ? std::clamp(static_cast<float>(seconds), .3f, 4.f) : 0.f; }
// Seconds between two shots: automatic = the table cadence; semi >= .35 s (an NPC does not mash); bolt >= 1.2 s (cycle).
constexpr float shotGap(const Spec& s) {
    const float i = s.interval > 0 ? s.interval : .1f;
    return s.action == Action::automatic ? i : s.action == Action::semi ? std::max(.35f, i) : std::max(1.2f, i);
}
// Automatic bursts: 3..5 rounds (machine gun 5..8); `roll` in [0, 1) picks one. Pause after a burst .45..0.7 s.
constexpr int burstLength(const Spec& s, float roll) {
    roll = std::clamp(roll, 0.f, .9999f);
    return s.cls == Class::machineGun ? 5 + static_cast<int>(roll * 4) : 3 + static_cast<int>(roll * 3);
}
// a sniper settles its aim before the first shot at a
// target (.8-1.2 s, `roll` in [0, 1)); it settles again after losing the target, its line of sight or its facing.
// an NPC gun AI cone (after the MCM scales) is multiplied by this
// factor of its Archery (clamped 0-100), linear on each side of 50: 0 = 133 %, 50 = 100 %, 100 = 66 %.
constexpr float archerySpread(float archery) {
    if (archery != archery) return 1.f;   // review C-L5: NaN Archery -> the plain cone
    const float a = std::clamp(archery, 0.f, 100.f);
    return a <= 50.f ? 1.f + .33f * (50.f - a) / 50.f : 1.f - .34f * (a - 50.f) / 50.f;
}
// the player's teammates use MCM [NpcGun]
// fSpreadFollower, every other NPC fSpread (both 0 - 5, default 2). NaN -> 1 (the gun's own cone).
constexpr float spreadFor(bool teammate, float others, float followers) {
    const float v = teammate ? followers : others;
    return v != v ? 1.f : std::clamp(v, 0.f, 5.f);
}
// an NPC's Haze gun fires only its own class's
// rounds (standard first, then silver, as the player's auto ammunition). Anything else (another class's rounds, none) is
// fixed by equipping the right rounds; with neither in the inventory the gun is dry and the NPC moves to another gun.
enum class AmmoFix : std::uint8_t { keep, equipStandard, equipSilver, dry };
constexpr AmmoFix fixAmmo(bool currentStandard, bool currentSilver, int standardStock, int silverStock) {
    if ((currentStandard && standardStock > 0) || (currentSilver && silverStock > 0)) return AmmoFix::keep;
    if (standardStock > 0) return AmmoFix::equipStandard;
    if (silverStock > 0) return AmmoFix::equipSilver;
    return AmmoFix::dry;
}
// the damage of an NPC's Haze gun hit grows with its Archery like the
// player's Gun Mastery (0.2 % per level): 0 = x1.00, 100 = x1.20, linear, clamped 0-100; NaN = x1.
constexpr float archeryDamage(float archery) {
    if (archery != archery) return 1.f;
    return 1.f + .2f * std::clamp(archery, 0.f, 100.f) / 100.f;
}
// Haze's own Archery = 80 at
// player level 1, +0.5 per player level, 100 from level 41 (her other stats follow the player's level in the ESP).
constexpr float companionArchery(unsigned playerLevel) {
    return std::min(100.f, 80.f + .5f * static_cast<float>(playerLevel > 1 ? playerLevel - 1 : 0));
}
// the chance that Haze joins the player, by the player's
// Marksmanship level (vanilla Archery skill without the Marksmanship module): 0-24 / 25-49 / 50-74 / 75+.
constexpr float recruitChance(unsigned level) { return level >= 75 ? 1.f : level >= 50 ? .66f : level >= 25 ? .33f : .10f; }
constexpr float aimTime(Class c, float roll) { return c == Class::sniper ? .8f + .4f * std::clamp(roll, 0.f, 1.f) : 0.f; }
struct Settle {
    std::uint32_t target = 0; float left = 0; bool armed = false;
    // ready to fire at `t` this update? `steady` = in range, facing and line of sight
    bool ready(Class c, std::uint32_t t, bool steady, float dt, float roll) {
        if (!steady || t != target) { target = steady ? t : 0; armed = false; }
        if (!steady) return false;
        if (!armed) { armed = true; left = aimTime(c, roll); }
        left = std::max(0.f, left - dt);
        return left <= 0;
    }
};
constexpr float burstPause(float roll) { return .45f + .25f * std::clamp(roll, 0.f, 1.f); }
constexpr float clampReload(double seconds) { return seconds > 0 ? std::clamp(static_cast<float>(seconds), .8f, 6.f) : 2.5f; }
// (gun pack request): a pack clip (pack gun or REPLACE TIME / CHAMBER line) is timed whole -
// the NPC phase ends with that third-person clip. FO4 clips run up to 11 s (Lever), so the ceiling is 12 s.
constexpr float clampPackReload(double seconds) { return seconds > 0 ? std::clamp(static_cast<float>(seconds), .8f, 12.f) : 2.5f; }
constexpr float clampPackPhase(double seconds) { return seconds > 0 ? std::clamp(static_cast<float>(seconds), .3f, 12.f) : 0.f; }

// Reload rules (PLAN N1): 1 empty -> at once; 2 tactical in a lull (magazine <= 1/3 and line of sight lost 1.5 s, target
// dead or out of range); 3 never while staggered / killmove / knocked down - a cancel retries after .5 s; 4 silent full
// refill when combat ends; 5 the table reload time (crossbow reload motion), shotguns in one action.
enum class Reload : std::uint8_t { none, empty, tactical };
inline constexpr float lullSeconds = 1.5f;
inline constexpr float cancelRetry = .5f;
inline constexpr float chargeGap = .1f;   // the reload clip has left its graph state before the Charge event
inline constexpr float cycleGap = .12f;   // the shot, then the cycle event

// `available` = rounds the NPC really has (inventory minus rounds already fired but not yet removed); infinite mode passes
// a large number. The magazine never holds more than `available`.
struct Magazine {
    int loaded = 0, burst = 0, burstTarget = 0;
    float cooldown = 0, elapsed = 0, duration = 0, chargeAt = 0;   // duration 0 = the spec's reload
    float cycleAt = 0, cycleLeft = 0;   // seconds to the cycle event / to its end (0 = no cycle)
    bool initialized = false, reloading = false, chargeSent = false, cycleSent = false;
    void init(const Spec& s, int available) {
        if (!initialized) { loaded = std::clamp(available, 0, s.capacity); initialized = true; }
    }
    void tick(float dt) { cooldown = std::max(0.f, cooldown - dt); if (reloading) elapsed += dt; if (cycleLeft > 0) { cycleAt -= dt; cycleLeft = std::max(0.f, cycleLeft - dt); } }
    // true once when the cycle clip is due / once when it has played (the caller clears the rank).
    bool cycleDue() { if (cycleLeft <= 0 || cycleSent || cycleAt > 0) return false; cycleSent = true; return true; }
    bool cycleDone() { if (!cycleSent || cycleLeft > 0) return false; cycleSent = false; return true; }
    bool cycling() const { return cycleLeft > 0; }
    void stopCycle() { cycleAt = cycleLeft = 0; }
    void cancel() { if (reloading) { reloading = false; elapsed = 0; } stopCycle(); duration = chargeAt = 0; chargeSent = false; burst = 0; cooldown = std::max(cooldown, cancelRetry); }
    Reload wants(const Spec& s, int available, bool lull) const {
        if (!initialized || reloading || cycleLeft > 0 || std::min(s.capacity, available) <= loaded) return Reload::none;
        if (loaded == 0) return Reload::empty;
        return lull && loaded * 3 <= s.capacity ? Reload::tactical : Reload::none;
    }
    bool start() { if (reloading) return false; stopCycle(); reloading = true; elapsed = 0; burst = 0; duration = chargeAt = 0; chargeSent = false; return true; }
    // the reload of this kind - tactical: the Tactical clip if the gun has one; empty: the reload, then the Charge clip
    // (its graph event goes out at chargeAt, a moment after the reload clip has ended).
    bool start(const Spec& s, Reload why) {
        if (!start()) return false;
        if (why == Reload::tactical && s.tacticalClip > 0) duration = s.tacticalClip;
        else if (why == Reload::empty && s.charge > 0) { chargeAt = s.reload + chargeGap; duration = chargeAt + s.charge; }
        return true;
    }
    // true once, when the Charge clip is due
    bool chargeDue() { if (!reloading || chargeAt <= 0 || chargeSent || elapsed < chargeAt) return false; chargeSent = true; return true; }
    bool complete(const Spec& s, int available) {
        if (!reloading || elapsed < (duration > 0 ? duration : s.reload)) return false;
        loaded = std::clamp(available, 0, s.capacity); reloading = false; elapsed = 0; duration = chargeAt = 0; chargeSent = false; cooldown = std::max(cooldown, .15f);
        return true;
    }
    void refill(const Spec& s, int available) {   // rule 4: combat ended - quietly full, nothing in progress
        loaded = std::clamp(available, 0, s.capacity); reloading = false; elapsed = 0; duration = chargeAt = 0; chargeSent = false; stopCycle(); burst = 0; cooldown = 0;
    }
    void clampTo(int available) { loaded = std::clamp(loaded, 0, std::max(0, available)); }
    bool canFire() const { return initialized && !reloading && loaded > 0 && cooldown <= 0; }
    // One shot left: `roll` / `pauseRoll` in [0, 1) choose the next burst length and the pause after it.
    void fired(const Spec& s, float roll, float pauseRoll) {
        --loaded;
        if (s.cycle > 0 && loaded > 0) { cycleAt = cycleGap; cycleLeft = cycleGap + s.cycle; cycleSent = false; cooldown = std::max(shotGap(s), cycleLeft + .1f); return; }
        if (s.action != Action::automatic) { cooldown = shotGap(s); return; }
        if (burstTarget <= 0) burstTarget = burstLength(s, roll);
        if (++burst >= burstTarget) { burst = 0; burstTarget = 0; cooldown = std::max(shotGap(s), burstPause(pauseRoll)); }
        else cooldown = shotGap(s);
    }
};

// Ammunition (option 3): shots are counted and removed together - when the stock runs out, combat ends, the gun is
// sheathed, the NPC dies or unloads, and before a save. Infinite mode never removes anything.
enum class AmmoMode : std::uint8_t { real, infinite };
inline constexpr int infiniteStock = 9999;
struct Ledger {
    int stock = 0;   // inventory count read at registration / reload
    int owed = 0;    // fired, not yet removed
    int available(AmmoMode m) const { return m == AmmoMode::infinite ? infiniteStock : std::max(0, stock - owed); }
    void shot(AmmoMode m) { if (m == AmmoMode::real) ++owed; }
    // Rounds to remove now (and forget); the caller removes exactly this many.
    int flush() { const int n = std::min(owed, std::max(0, stock)); stock -= n; owed = 0; return n; }
    void reread(int inventory) { stock = std::max(0, inventory); owed = std::min(owed, stock); }
};

// Lull tracking for rule 2: seconds without a usable line of sight.
struct Lull {
    float lost = 0;
    void see(bool visible, float dt) { lost = visible ? 0.f : lost + dt; }
    bool now(bool targetGone, bool outOfRange) const { return targetGone || outOfRange || lost >= lullSeconds; }
};

// Shots per update across all NPCs (projectile volume): .05 s ticks -> at most 8 launches each, ~160 per second.
inline constexpr int launchesPerTick = 8;
// the actor limit is the MCM [NpcGun] iMaxActors slider, 8-64, default 24 (was a fixed 16). A higher
// limit costs nothing by itself; only NPCs that really fight are tracked.
inline constexpr unsigned maxActorsDefault = 24, maxActorsMin = 8, maxActorsMax = 64;
// V8 (many minigun NPCs, limit raised to 64): how many NPCs refused at the limit may try again now.
inline constexpr std::size_t retrySlots(std::size_t waiting, std::size_t tracked, std::size_t limit) { return tracked >= limit ? 0 : std::min(waiting, limit - tracked); }
inline constexpr unsigned clampActors(float v) { return v != v ? maxActorsDefault : v <= maxActorsMin ? maxActorsMin : v >= maxActorsMax ? maxActorsMax : static_cast<unsigned>(v + .5f); }
}
