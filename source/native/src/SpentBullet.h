#pragma once
// Pure policy shared by the native guard and regression tests.
#include <algorithm>
namespace ufg {
// (corpse recovery report): any count, with or without extra data - a perk / engine add of 2 is a recovery too.
inline bool blockRecoveredBullet(bool ownedProjectile,bool matchingAmmo,int count,bool /*hasExtra*/){
    return ownedProjectile&&matchingAmmo&&count>0;
}
// A Haze-bullet add to an actor the same Haze ammo hit: dead -> blocked at any age (the corpse), alive -> within 60 s of the hit.
// Never the player (bought / picked up / traded ammo). markAge < 0 = no mark.
// review M2: never an add from a real reference (handed over by the player, from a container or another actor).
inline constexpr double markAliveSeconds=60.0,markKeepSeconds=1800.0;
inline bool blockMarkedRecovery(bool hazeBullet,bool player,double markAge,bool dead,bool fromReference=false){
    return hazeBullet&&!player&&!fromReference&&markAge>=0&&(dead?markAge<=markKeepSeconds:markAge<=markAliveSeconds);
}
// (F1, 1.5.97 report: the add guard never blocked a corpse round): the Haze ammo of one kind an actor legitimately holds, counted from its first Haze hit. Adds with a real
// source (a container, another actor, a world pickup) and our own gives are legit; a sourceless add is a recovery. Our own
// removals in flight (`self`) do not lower it. The corpse sweep removes count - legit.
struct LegitAmmo {
    int legit = 0, self = 0, expect = 0;
    void removed(int n) { const int k = std::min(std::max(n, 0), self); self -= k; legit = std::max(0, legit - (std::max(n, 0) - k)); }
    // returns the rounds of this add that are a recovery
    int added(int n, bool fromSource) {
        if (n <= 0) return 0;
        if (fromSource) { legit += n; return 0; }
        const int k = std::min(n, expect); expect -= k; legit += k;
        return n - k;
    }
    int excess(int count) const { return std::max(0, count - legit); }
};
}
