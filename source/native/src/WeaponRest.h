#pragma once
#include "DiagLog.h"
#include "NpcGunBridge.h"
// (pack request, - plan A, only if performance and stability are fine).
// Haze / pack clips hold the Weapon bone in the Haze model's axes (about 100-177 degrees off the vanilla poses). A motion of
// another mod or the base game (a run -> stop transition, an idle) puts the Weapon bone back in the vanilla axes, so a drawn
// Haze gun turns over in the hand. While such a motion plays, the gun model root (the biped clone under the Weapon bone) gets
// the correction  Weapon local^-1 * the gun's Haze rest pose  so the gun sits in the hand as in its own drawn idle. Bones, the
// skeleton and the graph are never touched.
// Data (no number in the code): Data/SKSE/Plugins/HazeWeaponRest.txt (core guns) and the pack gun files
// (Data/SKSE/Plugins/HazeArsenal/Guns/*.txt); a pack file's lines for a gun and view replace the core lines of that gun and view.
//   WEAPONREST|<plugin>|<formid>|<1p|3p>|qx,qy,qz,qw|tx,ty,tz[|label]   the gun's drawn-idle Weapon local (HKX xyzw), several
//                                                                        lines = several Haze poses, the first is the default
//   WEAPONFOREIGN|<1p|3p>|<name>|qx,qy,qz,qw|tx,ty,tz                   vanilla reference poses (core file only)
// (Vanya test of: "모션이 처음 출력된 순간은 총이 뒤집어진채로 보이다가 보정"; 1P TK Dodge not
// corrected - its pose is near no known vanilla pose): every frame the share of the correction follows the Weapon local's angle a
// to the nearest rest pose of the gun and view: a <= 15 deg none, 15-30 deg smoothstep, >= 30 deg full - no hold, no vanilla pose
// needed (WEAPONFOREIGN lines are read for the log only). Paused (blends out over 0.15 s, and blends in over 0.15 s after it) while
// a Haze action runs (player: reload, cycle, shot, draw, bash, akimbo; ADS drops at once; NPC: reload / cycle / aim, an attack
// state); off on a mount, in a kill move, sheathed. Reference: the rest pose last within 15 deg (else the first line).
// Pack surveys WEAPONREST_FALSE_POSITIVE_Z199/.json: Haze idle / movement clips stay near their rest lines (extra lines added
// where not); the core Hz02 3P sneak gait transitions (Weapon unkeyed at the skeleton rest = the flipped axes) are corrected.
// Main thread only: once per player update after the engine update - the player's current view, then the loaded high-process
// NPCs within reach holding a gun with rest lines (third person). Not in the Character::Update vfunc (it may run off the main
// thread). An NPC's correction is built on its last animation pose (one frame behind at most; foreign idles hold still).
// Nothing is saved; MCM [WeaponRest] bEnabled (default on).
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace hazeWeaponRest {
struct Pose { RE::NiMatrix3 r; RE::NiPoint3 t; std::string label; };
inline std::unordered_map<RE::FormID, std::array<std::vector<Pose>, 2>> rests;   // [0] 1p, [1] 3p; frozen after load
inline std::array<std::vector<Pose>, 2> foreign;
inline std::atomic_bool enabled{true};
inline constexpr float startAngle = 15.f, fullAngle = 30.f, blendSeconds = .15f;

inline RE::NiMatrix3 fromQuat(float x, float y, float z, float w) {
    // the engine's NiMatrix3 of a HKX rotation (checked: skeleton.nif WEAPON = this matrix of the skeleton.hkx quaternion)
    RE::NiMatrix3 m;
    m.entry[0][0] = 1 - 2 * (y * y + z * z); m.entry[0][1] = 2 * (x * y - z * w); m.entry[0][2] = 2 * (x * z + y * w);
    m.entry[1][0] = 2 * (x * y + z * w); m.entry[1][1] = 1 - 2 * (x * x + z * z); m.entry[1][2] = 2 * (y * z - x * w);
    m.entry[2][0] = 2 * (x * z - y * w); m.entry[2][1] = 2 * (y * z + x * w); m.entry[2][2] = 1 - 2 * (x * x + y * y);
    return m;
}
inline std::array<float, 4> toQuat(const RE::NiMatrix3& m) {   // x y z w
    const auto& e = m.entry; const float tr = e[0][0] + e[1][1] + e[2][2]; std::array<float, 4> q{};
    if (tr > 0) { const float s = std::sqrt(tr + 1.f) * 2; q = {(e[2][1] - e[1][2]) / s, (e[0][2] - e[2][0]) / s, (e[1][0] - e[0][1]) / s, .25f * s}; }
    else if (e[0][0] > e[1][1] && e[0][0] > e[2][2]) { const float s = std::sqrt(1.f + e[0][0] - e[1][1] - e[2][2]) * 2; q = {.25f * s, (e[0][1] + e[1][0]) / s, (e[0][2] + e[2][0]) / s, (e[2][1] - e[1][2]) / s}; }
    else if (e[1][1] > e[2][2]) { const float s = std::sqrt(1.f + e[1][1] - e[0][0] - e[2][2]) * 2; q = {(e[0][1] + e[1][0]) / s, .25f * s, (e[1][2] + e[2][1]) / s, (e[0][2] - e[2][0]) / s}; }
    else { const float s = std::sqrt(1.f + e[2][2] - e[0][0] - e[1][1]) * 2; q = {(e[0][2] + e[2][0]) / s, (e[1][2] + e[2][1]) / s, .25f * s, (e[1][0] - e[0][1]) / s}; }
    return q;
}
// cos of the angle between two rotations: (trace(A^T B) - 1) / 2
inline float cosBetween(const RE::NiMatrix3& a, const RE::NiMatrix3& b) {
    float t = 0; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) t += a.entry[i][j] * b.entry[i][j];
    return std::clamp((t - 1.f) * .5f, -1.f, 1.f);
}
inline float degrees(float c) { return std::acos(c) * 57.2957795f; }
inline RE::NiTransform blend(const RE::NiTransform& from, const RE::NiTransform& to, float w) {
    if (w >= 1.f) return to; if (w <= 0.f) return from;
    auto a = toQuat(from.rotate), b = toQuat(to.rotate);
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]; if (d < 0) { for (auto& v : b) v = -v; d = -d; }
    std::array<float, 4> q{};
    if (d > .9995f) { for (int i = 0; i < 4; ++i) q[i] = a[i] + (b[i] - a[i]) * w; }
    else { const float th = std::acos(d), s = std::sin(th), wa = std::sin((1 - w) * th) / s, wb = std::sin(w * th) / s; for (int i = 0; i < 4; ++i) q[i] = a[i] * wa + b[i] * wb; }
    const float n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]); for (auto& v : q) v /= n;
    RE::NiTransform out; out.rotate = fromQuat(q[0], q[1], q[2], q[3]);
    out.translate = from.translate + (to.translate - from.translate) * w; out.scale = from.scale; return out;
}
inline bool same(const RE::NiTransform& a, const RE::NiTransform& b) { return std::memcmp(&a, &b, sizeof(RE::NiTransform)) == 0; }

// ---- data ----
inline unsigned restLines = 0, foreignLines = 0, rejected = 0, guns = 0;
inline std::vector<std::string> split(const std::string& s, char c) { std::vector<std::string> out; std::size_t b = 0; for (;;) { auto e = s.find(c, b); out.push_back(s.substr(b, e - b)); if (e == std::string::npos) return out; b = e + 1; } }
inline bool numbers(const std::string& s, float* out, std::size_t n) {
    auto f = split(s, ','); if (f.size() != n) return false;
    for (std::size_t i = 0; i < n; ++i) { char* end = nullptr; out[i] = std::strtof(f[i].c_str(), &end); if (!end || *end || !std::isfinite(out[i])) return false; }
    return true;
}
inline bool pose(const std::string& q, const std::string& t, Pose& p) {
    float v[4], w[3]; if (!numbers(q, v, 4) || !numbers(t, w, 3)) return false;
    const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2] + v[3] * v[3]); if (n < .5f || n > 1.5f) return false;
    p.r = fromQuat(v[0] / n, v[1] / n, v[2] / n, v[3] / n); p.t = {w[0], w[1], w[2]}; return true;
}
inline int view(const std::string& s) { return s == "1p" ? 0 : s == "3p" ? 1 : -1; }
// one file: lines of this file replace earlier lines of the same gun and view (pack over core)
inline void readFile(const std::filesystem::path& path, bool core) {
    std::ifstream in(path, std::ios::binary); if (!in) return;
    std::unordered_map<RE::FormID, std::array<std::vector<Pose>, 2>> mine; std::string line; unsigned n = 0;
    const auto u8 = path.filename().u8string(); const std::string file(u8.begin(), u8.end());   // a name the code page cannot write
    auto dh = RE::TESDataHandler::GetSingleton();
    while (std::getline(in, line)) {
        ++n; if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("WEAPONREST|", 0) != 0 && line.rfind("WEAPONFOREIGN|", 0) != 0) continue;
        auto f = split(line, '|');
        if (f[0] == "WEAPONFOREIGN") {
            Pose p; const int v = f.size() == 5 ? view(f[1]) : -1;   // WEAPONFOREIGN|view|name|q|t
            if (!core || v < 0 || !pose(f[3], f[4], p)) { ++rejected; if (rejected <= 16) SKSE::log::warn("Weapon rest rejected {}:{}: WEAPONFOREIGN (core file, 1p|3p, name, q, t)", file, n); continue; }
            p.label = f[2]; foreign[v].push_back(std::move(p)); ++foreignLines; continue;
        }
        Pose p; const int v = f.size() == 6 || f.size() == 7 ? view(f[3]) : -1; char* end = nullptr;   // WEAPONREST|plugin|formid|view|q|t[|label]
        const auto local = v >= 0 ? std::strtoul(f[2].c_str(), &end, 16) : 0;
        auto form = (v >= 0 && local && end && !*end && dh) ? dh->LookupForm(static_cast<RE::FormID>(local), f[1]) : nullptr;
        if (v < 0 || !form || !form->IsWeapon() || !pose(f[4], f[5], p)) {
            ++rejected; if (rejected <= 16) SKSE::log::warn("Weapon rest rejected {}:{}: WEAPONREST (plugin, formid of a loaded weapon, 1p|3p, q, t, [label])", file, n); continue; }
        if (f.size() == 7) p.label = f[6];
        auto& list = mine[form->GetFormID()][v];
        if (auto i = std::find_if(list.begin(), list.end(), [&](const Pose& o) { return !p.label.empty() && o.label == p.label; }); i != list.end()) *i = std::move(p);
        else list.push_back(std::move(p));
        ++restLines;
    }
    for (auto& [id, views] : mine) for (int v = 0; v < 2; ++v) if (!views[v].empty()) rests[id][v] = std::move(views[v]);
}
inline void load() {
    rests.clear(); foreign = {}; restLines = foreignLines = rejected = 0;
    std::error_code ec;
    readFile("Data/SKSE/Plugins/HazeWeaponRest.txt", true);
    std::vector<std::filesystem::path> paths;
    if (std::filesystem::is_directory("Data/SKSE/Plugins/HazeArsenal/Guns", ec))
        for (const auto& e : std::filesystem::directory_iterator("Data/SKSE/Plugins/HazeArsenal/Guns", ec))
            if (auto x = e.path().extension().wstring(); e.is_regular_file(ec) && x.size() == 4 && _wcsicmp(x.c_str(), L".txt") == 0) paths.push_back(e.path());
    std::sort(paths.begin(), paths.end());
    for (const auto& p : paths) readFile(p, false);
    guns = static_cast<unsigned>(rests.size());
    SKSE::log::info("Haze weapon rest: {} guns, {} rest lines, {} foreign poses (1p {} / 3p {}), {} rejected", guns, restLines,
        foreignLines, foreign[0].size(), foreign[1].size(), rejected);
}

// ---- runtime ----
struct Slot {
    RE::NiPointer<RE::NiAVObject> root; RE::FormID gun = 0; RE::NiTransform original{}, written{};
    float weight = 0, resume = 1.f; bool wrote = false; int ref = -1; std::uint64_t frame = 0;
};
inline std::array<Slot, 2> player;   // 1p, 3p
inline std::unordered_map<RE::FormID, Slot> npcs; inline std::mutex npcMutex;
inline std::uint64_t frame = 0;
inline unsigned logs = 0, matchLogs = 0, seenLogs = 0;
inline double spentUs = 0, maxUs = 0; inline unsigned calls = 0, active = 0; inline std::chrono::steady_clock::time_point reportAt{};

inline void put(Slot& s, const RE::NiTransform& t) {
    if (!s.root) return;
    s.root->local = t; s.written = t; s.wrote = true; RE::NiUpdateData u{}; s.root->Update(u);
}
// the original back (only if nobody else wrote since), then forget
inline void release(Slot& s) {
    if (s.root && s.wrote && same(s.root->local, s.written)) { s.root->local = s.original; RE::NiUpdateData u{}; s.root->Update(u); }
    s = Slot{};
}
inline RE::NiAVObject* modelRoot(RE::Actor* a, const RE::TESForm* gun, bool first) {
    const auto& biped = a->GetBiped(first); if (!biped || !gun) return nullptr;
    for (auto i = static_cast<int>(RE::BIPED_OBJECTS::kHandToHandMelee); i < static_cast<int>(RE::BIPED_OBJECTS::kTotal); ++i) {
        auto& o = biped->objects[i];
        if (o.item == gun && o.partClone && o.partClone->parent && _stricmp(o.partClone->parent->name.c_str(), "WEAPON") == 0) return o.partClone.get();   // the model hangs on the Weapon bone
    }
    return nullptr;
}
// one actor and view. pause = a Haze action (no judging; an active correction blends out); hard = drop at once (player ADS:
// the aim lock owns nodes then, nothing else may write).
inline void step(Slot& s, RE::Actor* a, const RE::TESObjectWEAP* gun, int v, bool pause, bool hard, float dt, bool isPlayer) {
    auto it = gun ? rests.find(gun->GetFormID()) : rests.end();
    auto root = (it != rests.end() && !it->second[v].empty()) ? modelRoot(a, gun, v == 0) : nullptr;
    if (!root || root != s.root.get() || (gun && s.gun != gun->GetFormID())) {
        if (s.root) release(s);
        if (!root) return;
        s.root.reset(root); s.gun = gun->GetFormID(); s.original = root->local;
        if (hazeDiagOn() && seenLogs < 32) {   // check: the live Weapon local next to the data (HKX xyzw)
            ++seenLogs; const auto q = toQuat(root->parent->local.rotate); const auto& t = root->parent->local.translate;
            SKSE::log::info("Haze weapon rest bound (test): {} actor={:08X} gun={:08X} {} Weapon local q=({:.4f},{:.4f},{:.4f},{:.4f}) t=({:.3f},{:.3f},{:.3f}) rest lines={}",
                isPlayer ? "player" : "npc", a->GetFormID(), s.gun, v ? "3p" : "1p", q[0], q[1], q[2], q[3], t.x, t.y, t.z, it->second[v].size());
        }
    }
    s.frame = frame;
    const auto& list = it->second[v];
    const auto& bone = root->parent->local;
    // nearest Haze rest pose
    int best = -1; float bestCos = -2;
    for (int i = 0; i < static_cast<int>(list.size()); ++i) if (const float c = cosBetween(bone.rotate, list[i].r); c > bestCos) { bestCos = c; best = i; }
    const float angle = degrees(bestCos);
    if (angle <= startAngle) s.ref = best;   // the pose a correction holds: the rest pose last within 15 deg
    if (s.weight <= 0.f && !s.wrote) s.original = root->local;   // follow other writers while idle
    // no hold, no known foreign pose - the share grows with the distance from the gun's own rest poses (smoothstep 15-30 deg)
    float target = 0.f;
    if (!pause) { const float x = std::clamp((angle - startAngle) / (fullAngle - startAngle), 0.f, 1.f); target = x * x * (3.f - 2.f * x); }
    const float before = s.weight;
    if (hard) s.weight = 0.f;
    else if (pause) { s.resume = 0.f; s.weight = std::max(0.f, s.weight - dt / blendSeconds); }   // a Haze action: blend out
    else {
        if (s.resume < blendSeconds) { s.resume += dt; s.weight = target < s.weight ? target : std::min(target, s.weight + dt / blendSeconds); }   // just after one
        else s.weight = target;
    }
    if (logs < 64 && hazeDiagOn() && (before <= 0.f) != (s.weight <= 0.f)) {
        ++logs; int which = -1; float wc = -2;
        for (int j = 0; j < static_cast<int>(foreign[v].size()); ++j) if (const float c = cosBetween(bone.rotate, foreign[v][j].r); c > wc) { wc = c; which = j; }
        SKSE::log::info("Haze weapon rest {}: {} actor={:08X} gun={:08X} {} rest={} ({:.0f} deg from it; nearest vanilla pose {} {:.0f} deg){}", s.weight > 0.f ? "on" : "off",
            isPlayer ? "player" : "npc", a->GetFormID(), s.gun, v ? "3p" : "1p", list[s.ref < 0 ? 0 : s.ref].label.empty() ? std::string("default") : list[s.ref < 0 ? 0 : s.ref].label,
            angle, which < 0 ? std::string("-") : foreign[v][which].label, which < 0 ? 0.f : degrees(wc), pause ? " - Haze action" : "");
    } else if (hazeDiagOn() && !pause && angle <= 1.f && matchLogs < 32) {   // check: the HKX convention
        ++matchLogs; SKSE::log::info("Haze weapon rest match (test): gun={:08X} {} rest={} within 1 deg", s.gun, v ? "3p" : "1p", list[best].label.empty() ? std::string("default") : list[best].label);
    }
    if (s.weight <= 0.f) {
        if (s.wrote) { if (same(root->local, s.written)) { root->local = s.original; RE::NiUpdateData u{}; root->Update(u); } s.wrote = false; }
        return;
    }
    if (s.wrote && !same(root->local, s.written)) { s.original = root->local; }   // another writer changed it: build on that
    RE::NiTransform rest; rest.rotate = list[s.ref < 0 ? 0 : s.ref].r; rest.translate = list[s.ref < 0 ? 0 : s.ref].t; rest.scale = 1.f;
    const auto full = bone.Invert() * rest * s.original;
    put(s, blend(s.original, full, s.weight)); ++active;
}
inline bool drawn(RE::Actor* a) {
    return a->GetWeaponState() == RE::WEAPON_STATE::kDrawn;
}
inline bool excluded(RE::Actor* a) { return a->IsOnMount() || a->IsInKillMove() || a->IsDead(); }
inline bool npcBusy(RE::FormID id) {
    std::scoped_lock g(hazeNpc::mutex); auto i = hazeNpc::states.find(id);
    return i != hazeNpc::states.end() && (i->second.mag.reloading || i->second.mag.cycling() || i->second.aim != 0);   // + aiming (survey G4: pack sneak aim)
}
inline constexpr float npcRange = 8192.f;   // game units from the player
// the loaded high-process NPCs (main thread, from the player update)
inline void updateNpcs(RE::PlayerCharacter* p, float dt) {
    if (!p) return;
    const auto begin = std::chrono::steady_clock::now();
    const bool on = enabled.load() && !rests.empty();
    std::scoped_lock g(npcMutex);
    if (!on) { for (auto& [id, s] : npcs) release(s); npcs.clear(); return; }
    if (auto lists = RE::ProcessLists::GetSingleton()) lists->ForEachHighActor([&](RE::Actor* a) {
        if (!a || a->IsPlayerRef()) return RE::BSContainer::ForEachResult::kContinue;
        const bool loaded = a->Is3DLoaded() && !excluded(a) && a->GetPosition().GetDistance(p->GetPosition()) <= npcRange;
        auto obj = loaded ? a->GetEquippedObject(false) : nullptr; auto gun = obj ? obj->As<RE::TESObjectWEAP>() : nullptr;
        const bool known = gun && rests.contains(gun->GetFormID()) && drawn(a);
        auto i = npcs.find(a->GetFormID());
        if (!known) { if (i != npcs.end()) { release(i->second); npcs.erase(i); } return RE::BSContainer::ForEachResult::kContinue; }
        auto& s = i != npcs.end() ? i->second : npcs[a->GetFormID()];
        const bool pause = a->GetAttackState() != RE::ATTACK_STATE_ENUM::kNone || npcBusy(a->GetFormID());
        step(s, a, gun, 1, pause, false, dt, false);
        return RE::BSContainer::ForEachResult::kContinue;
    });
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count();
    spentUs += us; if (us > maxUs) maxUs = us;
}
// Player, after the engine update. firstPerson: the camera view; ownAction: a Haze action of the player; hard: ADS (Update.inl).
inline void updatePlayer(RE::PlayerCharacter* p, const RE::TESObjectWEAP* gun, bool firstPerson, bool ownAction, bool hard, float dt) {
    ++frame; const auto begin = std::chrono::steady_clock::now();
    const bool on = enabled.load() && !rests.empty() && p && p->Is3DLoaded();
    const int v = firstPerson ? 0 : 1;
    if (!on || !gun) { for (auto& s : player) if (s.root) release(s); }
    else {
        if (player[1 - v].root) release(player[1 - v]);
        const bool pause = ownAction || !drawn(p) || excluded(p) || p->GetAttackState() != RE::ATTACK_STATE_ENUM::kNone;   // + a bash (survey G5)
        step(player[v], p, gun, v, pause || hard, hard, dt, true);
    }
    { const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - begin).count(); spentUs += us; if (us > maxUs) maxUs = us; }
    ++calls; updateNpcs(p, dt);
    // NPC slots not updated for a second (unloaded, gone): forget (their nodes are held until then)
    if ((frame & 63) == 0) { std::scoped_lock g(npcMutex); for (auto i = npcs.begin(); i != npcs.end();) { if (frame - i->second.frame > 120) { release(i->second); i = npcs.erase(i); } else ++i; } }
    if (hazeDiagOn()) {
        const auto now = std::chrono::steady_clock::now();
        if (now >= reportAt) {
            if (calls) { std::size_t n; { std::scoped_lock g(npcMutex); n = npcs.size(); }
                SKSE::log::info("Haze weapon rest cost (test): {:.2f} us per frame (max {:.1f}), NPC slots {}, corrected writes {} over {} frames",
                    spentUs / calls, maxUs, n, active, calls); }
            spentUs = 0; maxUs = 0; calls = 0; active = 0; reportAt = now + std::chrono::seconds(20);
        }
    }
}
inline void settings(bool on) {
    if (on != enabled.load()) SKSE::log::info("Haze weapon rest correction {}", on ? "on" : "off");
    enabled = on;
}
}
