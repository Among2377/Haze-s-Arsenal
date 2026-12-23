#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
// (1.0; R1): the barrel spin-up of a SPINUP gun (pack line, player only,
// not saved - a load starts idle).
//   idle -> up   the trigger is held: no shot is authorized for `up` seconds
//   up   -> spun the barrel is at speed: the ordinary automatic path fires
//   spun -> down released, out of ammo, reloading, a fault, sprinting, sheathed: `down` seconds
//   down -> idle
// Pressing again while it spins down starts the spin-up from the spin left (half way down = half of the spin-up still to go);
// releasing during the spin-up spins down only the spin it reached. up <= 0 (a look / part `spinup set 0`) = no spin-up.
namespace hazeSpin {
enum class Phase : std::uint8_t { idle = 0, up = 1, spun = 2, down = 3 };
struct Spin {
    Phase phase = Phase::idle;
    float t = 0;   // seconds into the phase (up / down; spun counts too, for a looping clip)
    void reset() { phase = Phase::idle; t = 0; }
    // One frame. Returns true when the phase changed (also down -> up).
    bool tick(bool want, float up, float down, float dt) {
        const Phase before = phase;
        if (!std::isfinite(dt) || dt < 0) dt = 0;
        if (!std::isfinite(up) || up <= 0) { reset(); return before != phase; }
        if (!std::isfinite(down) || down < 0) down = 0;
        if (want) {
            if (phase == Phase::idle) { phase = Phase::up; t = 0; }
            else if (phase == Phase::down) { const float left = down > 0 ? std::clamp(1.f - t / down, 0.f, 1.f) : 0.f; phase = Phase::up; t = up * left; }
            else t += dt;
            if (phase == Phase::up && t >= up) { phase = Phase::spun; t = 0; }
        } else {
            if (phase == Phase::up) { const float reached = std::clamp(t / up, 0.f, 1.f); phase = Phase::down; t = down * (1.f - reached); }
            else if (phase == Phase::spun) { phase = Phase::down; t = 0; }
            else if (phase == Phase::down) t += dt;
            if (phase == Phase::down && t >= down) { phase = Phase::idle; t = 0; }
        }
        return before != phase;
    }
    [[nodiscard]] bool ready() const { return phase == Phase::spun; }
    // The phase length for a clip's rate (spun has none: its clip loops at its own speed).
    [[nodiscard]] static float length(Phase p, float up, float down) { return p == Phase::up ? up : p == Phase::down ? down : 0.f; }
};
}
