#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

// V5: the slide of a core pistol.
// One confirmed shot = back, a moment open, forward; no round left = it stays back until the gun is loaded (then it runs
// forward). Pure numbers, 0 = closed, 1 = open; hand 0 = right / the only gun, 1 = the akimbo left gun.
namespace hazeSlide {
inline constexpr double back = 0.024, dwell = 0.020, forward = 0.062, close = 0.055;
constexpr float cycle(double age) {   // one shot
    if (!(age >= 0) || age >= back + dwell + forward) return 0.f;
    if (age < back) return static_cast<float>(age / back);
    if (age < back + dwell) return 1.f;
    const double t = (age - back - dwell) / forward; return static_cast<float>(1.0 - t * t * (3.0 - 2.0 * t));
}
struct Hand {
    double shotAt = -1, heldAt = -1, closedAt = -1; bool held = false;
    void shot(double now) { shotAt = now; closedAt = -1; }
    void observe(bool hold, double now, bool first) {   // first = a gun just taken up: no motion, it is simply open or closed
        if (hold == held && !first) return;
        held = hold; heldAt = hold && !first ? now : -1; closedAt = !hold && !first ? now : -1;
        if (first) shotAt = -1;
    }
    [[nodiscard]] float travel(double now) const {
        const double age = shotAt >= 0 ? now - shotAt : -1; const float c = cycle(age);
        if (held) {
            if (age >= 0 && age < back) return c;                                       // the last round's stroke
            const double t = heldAt >= 0 ? now - heldAt : back; return std::max(c, static_cast<float>(std::clamp(t / back, 0.0, 1.0)));
        }
        const double t = closedAt >= 0 ? now - closedAt : close;
        return t < 0 || t >= close ? c : std::max(c, static_cast<float>(1.0 - (t / close) * (t / close)));
    }
};
// Is this hand's slide held open? loaded = its rounds. While its own magazine reload runs: open for an empty-gun reload until
// the slide is let go (charged), closed for a reload with a round left.
constexpr bool heldOpen(int loaded, bool needsCycle, bool reloading, bool emptyReload, bool charged) {
    if (reloading) return emptyReload && !charged;
    return loaded <= 0 || needsCycle;
}
}
