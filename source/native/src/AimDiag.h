#pragma once
#include "DiagLog.h"   //
// diagnostics for (start the deferred core requests while testing).
//  6: in first-person ADS the aim line leaves the screen centre when looking up / down.
//  7: in ADS the muzzle twists to the opposite side while strafing.
// 15: in third-person ADS, crouched and standing still, the muzzle points diagonally down (Haze Mosin too).
// Measures only - changes nothing. Active only when Data/SKSE/Plugins/HazeAimDiag.ini exists (shipped in the diagnostic
// switch patch, never in a release). While the player is in ADS with a weapon drawn, every frame records, from the
// weapon root of the current view (barrel = model +Y) and the camera centre ray:
//   axisV / axisH  barrel direction vs camera forward, up / right components (deg)
//   aimV / aimH    where the barrel points 1000 units ahead, seen from the camera (deg)
//   roll           weapon up (+Z) vs camera up around the view axis (deg)
//   pos            weapon root in camera space (right, forward, up)
//   tdm            the TDM_Pitch value Haze wrote this frame (3rd person; 0 when not written)
// First person: binned by camera pitch (10 deg) and strafe direction (camera-right speed: left < -40, still, right > 40).
// Third person: binned by stance x motion (stand/sneak x still/move, horizontal speed 40 units/s).
// A summary is logged when ADS ends and every 10 s of ADS ("Aim diag ..."); the bins then reset.
#include <array>
#include <cmath>
#include <filesystem>
namespace hazeAimDiag {
struct Bin { unsigned n = 0; double axisV = 0, axisH = 0, aimV = 0, aimH = 0, roll = 0, px = 0, py = 0, pz = 0, tdm = 0; };
inline bool enabled = false;
inline std::array<Bin, 19> pitchBins{};
inline std::array<Bin, 3> strafeBins{};
inline std::array<Bin, 4> thirdBins{};   // stand still, stand move, sneak still, sneak move
inline std::array<std::array<Bin, 19>, 2> thirdPitch{};   // [stand, sneak] x camera pitch (10 deg)
inline double collected = 0;
inline int lastView = -1;
inline bool havePos = false;
inline RE::NiPoint3 lastPos{};
inline void init() {
    std::error_code ec; enabled = hazeTestDiag && std::filesystem::exists("Data/SKSE/Plugins/HazeAimDiag.ini", ec);   // test builds only
    if (enabled) SKSE::log::info("Aim diag: enabled (ADS aim line: 1st person by pitch / strafe, 3rd person by stance / motion; measurement only)");
}
inline double deg(double r) { return r * 57.29577951308232; }
inline RE::NiPoint3 cross(const RE::NiPoint3& a, const RE::NiPoint3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float dot(const RE::NiPoint3& a, const RE::NiPoint3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline void add(Bin& b, double av, double ah, double v, double h, double roll, const RE::NiPoint3& p, double tdm) {
    ++b.n; b.axisV += av; b.axisH += ah; b.aimV += v; b.aimH += h; b.roll += roll; b.px += p.x; b.py += p.y; b.pz += p.z; b.tdm += tdm;
}
inline void dump(const char* why) {
    auto line = [](const char* label, int key, const Bin& b) {
        if (!b.n) return;
        const double n = b.n;
        SKSE::log::info("Aim diag {} {:>4} n={:>5} axisV={:+.2f} axisH={:+.2f} aimV={:+.2f} aimH={:+.2f} roll={:+.2f} pos=({:+.2f},{:+.2f},{:+.2f}) tdm={:+.2f}",
            label, key, b.n, b.axisV / n, b.axisH / n, b.aimV / n, b.aimH / n, b.roll / n, b.px / n, b.py / n, b.pz / n, b.tdm / n);
    };
    unsigned total = 0; for (auto& b : pitchBins) total += b.n; for (auto& b : thirdBins) total += b.n;
    if (!total) return;
    SKSE::log::info("Aim diag summary ({}) frames={}", why, total);
    for (std::size_t i = 0; i < pitchBins.size(); ++i) line("fp-pitch", static_cast<int>(i) * 10 - 90, pitchBins[i]);
    const char* names[3] = {"fp-left", "fp-still", "fp-right"};
    for (std::size_t i = 0; i < 3; ++i) line(names[i], 0, strafeBins[i]);
    const char* third[4] = {"tp-stand-still", "tp-stand-move", "tp-sneak-still", "tp-sneak-move"};
    for (std::size_t i = 0; i < 4; ++i) line(third[i], 0, thirdBins[i]);
    for (std::size_t s = 0; s < 2; ++s) for (std::size_t i = 0; i < 19; ++i) line(s ? "tp-sneak-pitch" : "tp-stand-pitch", static_cast<int>(i) * 10 - 90, thirdPitch[s][i]);
    pitchBins = {}; strafeBins = {}; thirdBins = {}; thirdPitch = {}; collected = 0;
}
inline RE::NiAVObject* weaponRoot(RE::PlayerCharacter* p, const RE::TESForm* gun, bool first) {
    const auto& biped = p->GetBiped(first); if (!biped || !gun) return nullptr;
    for (auto i = static_cast<int>(RE::BIPED_OBJECTS::kHandToHandMelee); i < static_cast<int>(RE::BIPED_OBJECTS::kTotal); ++i) {
        auto& o = biped->objects[i]; if (o.item == gun && o.partClone) return o.partClone.get();
    }
    return nullptr;
}
// Main thread, once per update, after the weapon visuals. view: 0 first-person ADS, 9 third-person ADS, -1 not in ADS.
inline void update(RE::PlayerCharacter* p, float dt, int view, const RE::TESForm* gun, float tdmPitch) {
    if (!enabled || !p) return;
    if (view != 0 && view != 9) { if (lastView >= 0) dump("ADS ended"); lastView = -1; havePos = false; return; }
    if (lastView >= 0 && lastView != view) dump("view changed");
    lastView = view;
    auto camera = RE::PlayerCamera::GetSingleton(); if (!camera || !camera->cameraRoot) return;
    RE::NiCamera* cam = nullptr;
    for (auto& c : camera->cameraRoot->GetChildren()) if ((cam = netimmerse_cast<RE::NiCamera*>(c.get()))) break;
    RE::NiPoint3 origin, forward;
    if (!cam || !cam->WindowPointToRay(1, 1, origin, forward, 2.f, 2.f) || forward.Unitize() < 0.5f) return;
    auto right = cross(forward, RE::NiPoint3{0, 0, 1}); if (right.Unitize() < 0.1f) return;
    const auto up = cross(right, forward);
    auto root = weaponRoot(p, gun, view == 0); if (!root) return;
    const auto& w = root->world;
    auto barrel = w.rotate.GetVectorY(); if (barrel.Unitize() < 0.5f) return;
    auto wup = w.rotate.GetVectorZ(); wup.Unitize();
    const auto rel = w.translate - origin;
    auto ahead = w.translate + barrel * 1000.f - origin; ahead.Unitize();
    const double axisV = deg(std::asin(std::clamp(dot(barrel, up), -1.f, 1.f))), axisH = deg(std::asin(std::clamp(dot(barrel, right), -1.f, 1.f)));
    const double aimV = deg(std::asin(std::clamp(dot(ahead, up), -1.f, 1.f))), aimH = deg(std::asin(std::clamp(dot(ahead, right), -1.f, 1.f)));
    const double roll = deg(std::atan2(dot(wup, right), dot(wup, up)));
    const RE::NiPoint3 local{dot(rel, right), dot(rel, forward), dot(rel, up)};
    const auto pos = p->GetPosition();
    float side = 0.f, speed = 0.f;
    if (havePos && dt > 0.0001f) {
        const auto d = pos - lastPos; side = dot(d, right) / dt;
        speed = std::sqrt(d.x * d.x + d.y * d.y) / dt;
    }
    if (view == 0) {
        const double pitch = deg(std::asin(std::clamp(forward.z, -1.f, 1.f)));
        const auto pi = static_cast<std::size_t>(std::clamp(static_cast<int>(std::floor((pitch + 95.0) / 10.0)), 0, 18));
        add(pitchBins[pi], axisV, axisH, aimV, aimH, roll, local, 0);
        if (havePos) add(strafeBins[side < -40.f ? 0 : side > 40.f ? 2 : 1], axisV, axisH, aimV, aimH, roll, local, 0);
    } else if (havePos) {
        const std::size_t b = (p->IsSneaking() ? 2 : 0) + (speed > 40.f ? 1 : 0);
        add(thirdBins[b], axisV, axisH, aimV, aimH, roll, local, tdmPitch);
        const double pitch = deg(std::asin(std::clamp(forward.z, -1.f, 1.f)));
        const auto pi = static_cast<std::size_t>(std::clamp(static_cast<int>(std::floor((pitch + 95.0) / 10.0)), 0, 18));
        add(thirdPitch[p->IsSneaking() ? 1 : 0][pi], axisV, axisH, aimV, aimH, roll, local, tdmPitch);
    }
    lastPos = pos; havePos = true;
    collected += dt; if (collected >= 10.0) dump("10 s");
}
}
