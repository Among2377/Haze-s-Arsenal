#pragma once
// (MCM [AimPredict] bEnabled, default off): ADS predicted aim point.
// The player's next shot draws its spread from a pre-rolled pair (u, v) instead of a fresh one; the main update projects
// that shot direction (current bloom cone, camera ray) to the screen and publishes the offset from the screen centre.
// The centered crosshair (HazeSmoothCamCrosshair, export HazeAimPrediction) and the scope overlay reticle move there.
// Recoil already turns the camera, so the screen centre follows it; only the random spread is shown.
// Offsets: fractions of the screen width / height, +x right, +y down. weapon = 0: nothing to show.
#include <atomic>
#include <cmath>
#include <cstdint>
namespace hazeAimPredict {
inline std::atomic_bool enabled{false}, seeded{false};
inline std::atomic<float> u{0.f}, v{0.f};
inline std::atomic<float> dx{0.f}, dy{0.f};
inline std::atomic<std::uint32_t> weapon{0};
// review L11: the sight-line offsets, the applied offsets and the kick were removed (dead since
// the vertical / horizontal recoil moves the view). `weapon` != 0: the next player shot of that gun keeps its first-person ADS spread share (per gun).
inline void idle() { weapon.store(0); }   // no snap back
inline void reroll(float a, float b) { u.store(a, std::memory_order_relaxed); v.store(b, std::memory_order_relaxed); seeded.store(true, std::memory_order_release); }
// The pair the shot uses: the pre-rolled one (then a fresh pair is stored for the next shot), or fresh when not predicting.
inline void draw(bool predict, float& a, float& b) {
    if (!predict || !seeded.load(std::memory_order_acquire)) { if (predict) reroll(a, b); return; }
    const float pu = u.load(std::memory_order_relaxed), pv = v.load(std::memory_order_relaxed);
    reroll(a, b); a = pu; b = pv;
}
}
