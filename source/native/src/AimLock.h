#pragma once
#include "IniCache.h"
#include "MinHook.h"   // camera hook
#include "DiagLog.h"
#include "RuntimeProfile.h"   // review L10: the camera hook IDs
#include "AdsPolicy.h"        // hazeADS::sectionFlag
#include <optional>
// ADS aim-line correction ("aim lock").
//  First person: measured with AimDiag.h, the gun followed only ~72 % of
//    the camera pitch and turned ~5 deg against the strafe direction. The lowest 1st-person skeleton node above both hands
//    and the weapon is turned about the camera so the barrel (weapon model +Y) lies on the camera centre ray.
//  Third person: crouched-still ADS followed only ~27 % of the camera pitch. Both upper arms (NPC L/R UpperArm) are
//    turned together about the shoulder midpoint so the barrel points at the crosshair point (camera ray, 3000 units
//    ahead); Haze's TDM pitch lean stays as it is and this fills the rest. Stand / crouch / move, Haze and pack guns alike.
//    (SMP hair stretched while looking up / down; "팔만 보정"): it used to turn NPC Spine1,
//    which moved the head and its physics hair after the physics read; the arms leave head, hair and chest untouched.
// Runs on the main thread after the engine's actor update (this frame's animation locals are written), only while aiming
// with the weapon ready (not reloading / cycling). The animated local is restored before the next engine update when
// nothing else rewrote it. Settings: MCM [AimLock] bFirstPerson / bThirdPerson (default on).
#include "AimPredict.h"
#include "AimStill.h"
#include "CameraHold.h"   // CINEMACAM ADS camera hold
#include <array>
#include <cmath>
#include <fstream>
#include <string>
namespace hazeAimLock {
inline bool firstEnabled = true, thirdEnabled = true;
inline unsigned logs = 0;
inline void readSettings() {
    bool fp = true, tp = true;
    for (const char* path : {"Data/MCM/Config/Haze_Arsenal/settings.ini", "Data/MCM/Settings/Haze_Arsenal.ini"}) {
        // review L14: the shared MCM flag reader (0 / 1, also 1.0 / true / false), like the other new options.
        if (auto in = hazeIni::open(path); in) fp = hazeADS::sectionFlag(in, "[AimLock]", "bFirstPerson", fp);
        if (auto in = hazeIni::open(path); in) tp = hazeADS::sectionFlag(in, "[AimLock]", "bThirdPerson", tp);
    }
    firstEnabled = fp; thirdEnabled = tp;
    SKSE::log::info("Aim lock (ADS aim line on the camera ray): first person {}, third person {}", fp ? "on" : "off", tp ? "on" : "off");
}
inline RE::NiPoint3 cross(const RE::NiPoint3& a, const RE::NiPoint3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float dot(const RE::NiPoint3& a, const RE::NiPoint3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
// Rotation by `angle` (rad, right-handed) about unit `k`, column-vector convention (v' = R v).
inline RE::NiMatrix3 rodrigues(const RE::NiPoint3& k, float angle) {
    const float c = std::cos(angle), s = std::sin(angle), t = 1.f - c;
    RE::NiMatrix3 m;
    m.entry[0][0] = t * k.x * k.x + c;       m.entry[0][1] = t * k.x * k.y - s * k.z; m.entry[0][2] = t * k.x * k.z + s * k.y;
    m.entry[1][0] = t * k.x * k.y + s * k.z; m.entry[1][1] = t * k.y * k.y + c;       m.entry[1][2] = t * k.y * k.z - s * k.x;
    m.entry[2][0] = t * k.x * k.z - s * k.y; m.entry[2][1] = t * k.y * k.z + s * k.x; m.entry[2][2] = t * k.z * k.z + c;
    return m;
}
inline RE::NiPoint3 mul(const RE::NiMatrix3& m, const RE::NiPoint3& v) {
    return {m.entry[0][0] * v.x + m.entry[0][1] * v.y + m.entry[0][2] * v.z, m.entry[1][0] * v.x + m.entry[1][1] * v.y + m.entry[1][2] * v.z,
            m.entry[2][0] * v.x + m.entry[2][1] * v.y + m.entry[2][2] * v.z};
}
inline RE::NiMatrix3 mul(const RE::NiMatrix3& a, const RE::NiMatrix3& b) {
    RE::NiMatrix3 r;
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.entry[i][j] = a.entry[i][0] * b.entry[0][j] + a.entry[i][1] * b.entry[1][j] + a.entry[i][2] * b.entry[2][j];
    return r;
}
inline RE::NiMatrix3 transpose(const RE::NiMatrix3& a) { RE::NiMatrix3 r; for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) r.entry[i][j] = a.entry[j][i]; return r; }
inline bool same(const RE::NiTransform& a, const RE::NiTransform& b) {
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) if (a.rotate.entry[i][j] != b.rotate.entry[i][j]) return false;
    return a.translate.x == b.translate.x && a.translate.y == b.translate.y && a.translate.z == b.translate.z && a.scale == b.scale;
}
inline bool descends(RE::NiAVObject* o, RE::NiAVObject* a) { for (; o; o = o->parent) if (o == a) return true; return false; }
inline RE::NiCamera* niCamera() {
    auto camera = RE::PlayerCamera::GetSingleton(); if (!camera || !camera->cameraRoot) return nullptr;
    for (auto& c : camera->cameraRoot->GetChildren()) if (auto v = netimmerse_cast<RE::NiCamera*>(c.get())) return v;
    return nullptr;
}
inline RE::NiAVObject* weaponOf(RE::PlayerCharacter* p, const RE::TESForm* gun, bool first) {
    const auto& biped = p->GetBiped(first); if (!biped || !gun) return nullptr;
    for (auto i = static_cast<int>(RE::BIPED_OBJECTS::kHandToHandMelee); i < static_cast<int>(RE::BIPED_OBJECTS::kTotal); ++i)
        if (auto& o = biped->objects[i]; o.item == gun && o.partClone) return o.partClone.get();
    return nullptr;
}
inline bool cameraRay(RE::NiPoint3& eye, RE::NiPoint3& forward) {
    auto camera = RE::PlayerCamera::GetSingleton(); if (!camera || !camera->cameraRoot) return false;
    RE::NiCamera* view = nullptr;
    for (auto& c : camera->cameraRoot->GetChildren()) if ((view = netimmerse_cast<RE::NiCamera*>(c.get()))) break;
    return view && view->WindowPointToRay(1, 1, eye, forward, 2.f, 2.f) && forward.Unitize() >= 0.5f;
}
inline unsigned requestSerial = 0;   // one per player update (request)
// (v14 A4, test builds): the moving first-person error split by stage - the sight line against the camera forward
// at the lock (actor update), after the camera update, and rendered (next update start); and the 1P root's turn against
// the camera between the lock and the rendered frame.
struct Stage { bool valid = false; RE::NiMatrix3 cam{}, root{}; float lineDeg = 0.f; };
inline Stage stageLock, stageCamera;
inline float hookTurnDeg = -1.f, hookAfterDeg = -1.f; inline unsigned hookLogs = 0;   // the camera-hook turn
// One correction context (first person or third person).
struct Lock {
    struct Owned { RE::NiPointer<RE::NiNode> node; RE::NiTransform original{}, written{}; };
    std::array<Owned, 2> owned{};
    bool sign = true;
    RE::NiAVObject* cachedRoot = nullptr; RE::NiAVObject* cachedWeapon = nullptr; std::array<RE::NiPointer<RE::NiNode>, 2> cachedNodes{};   // held - the second arm was a bare address
    float reliefRamp = 0.f;   // the eye-relief move eases in on ADS entry
    unsigned lastApplied = 0;  // the request serial of the last first-person lock
    RE::NiPoint3 reliefLocal{}; bool reliefSet = false;   // the eased eye-relief offset in the hands pivot's parent frame
    // review M3: the pivot and the local the last lock wrote, kept past restore() (restore gives the node its
    // animated local back before the engine update; the shot / muzzle flash of that update map through it in shownBy).
    RE::NiPointer<RE::NiNode> shownPivot; RE::NiTransform shownWritten{};
    void markShown() { shownPivot = owned[0].node; shownWritten = owned[0].written; lastApplied = requestSerial; }
    // move the nodes rigidly by a world offset after this frame's turn (or alone) and own the result like turn() does.
    void move(std::array<RE::NiNode*, 2> nodes, const RE::NiPoint3& d) {
        RE::NiUpdateData update{};
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            auto node = nodes[i]; if (!node || !node->parent) continue;
            if (!(owned[i].node.get() == node && same(node->local, owned[i].written))) owned[i] = Owned{RE::NiPointer<RE::NiNode>(node), node->local, node->local};
            RE::NiTransform t = node->world; t.translate += d;
            const auto& pw = node->parent->world; const auto Pt = transpose(pw.rotate);
            node->local.translate = mul(Pt, t.translate - pw.translate) / pw.scale; node->Update(update);
            owned[i].written = node->local;
        }
    }
    void restore() {
        for (auto& o : owned) { if (!o.node) continue; if (same(o.node->local, o.written)) o.node->local = o.original; o.node.reset(); }
    }
    bool holds(RE::NiAVObject* weapon, RE::NiAVObject* root) const {   // every cached node still below this root, one of them above the weapon
        bool above = false;
        for (const auto& n : cachedNodes) if (n) { if (root && !descends(n.get(), root)) return false; above = above || descends(weapon, n.get()); }
        return above;
    }
    // Turn `nodes` rigidly together about the world point `pivot` (none: the midpoint of the two nodes' joints, or the
    // single node's own joint) so the weapon barrel points along want(weapon).
    // line: the line of the weapon model that should point along want (barrel +Y, or a pack sight line -).
    template <class Want>
    // shiftModel (sight calibration): a gun-model-frame offset the whole weapon is moved by after the turn (the hands
    // follow), so a calibrated line passes where the pack line did.
    void turn(std::array<RE::NiNode*, 2> nodes, RE::NiAVObject* weapon, const RE::NiPoint3* pivotPoint, Want want, float maxAngle, const char* label,
              const RE::NiPoint3& line = RE::NiPoint3{0.f, 1.f, 0.f}, const RE::NiPoint3* shiftModel = nullptr) {
        RE::NiUpdateData update{};
        for (auto n : nodes) if (n) n->Update(update);      // this frame's animated locals -> world
        auto err = [&] { auto b = mul(weapon->world.rotate, line); b.Unitize(); return std::acos(std::clamp(dot(b, want(weapon)), -1.f, 1.f)); };
        auto barrel = mul(weapon->world.rotate, line); if (barrel.Unitize() < 0.5f) return;
        const auto target = want(weapon);
        auto axis = cross(barrel, target); const float s = axis.Unitize();
        float angle = std::atan2(s, dot(barrel, target));
        std::array<RE::NiTransform, 2> L{}, P{};
        for (std::size_t i = 0; i < nodes.size(); ++i) if (nodes[i]) { L[i] = nodes[i]->local; P[i] = nodes[i]->parent->world; }
        auto shift = [&] {
            if (!shiftModel) return false;
            const auto d = mul(weapon->world.rotate, *shiftModel) * (-weapon->world.scale);
            if (!std::isfinite(d.x) || !std::isfinite(d.y) || !std::isfinite(d.z) || d.Length() > 20.f) return false;
            for (std::size_t i = 0; i < nodes.size(); ++i) {
                auto node = nodes[i]; if (!node || !node->parent) continue;
                RE::NiTransform t = node->world; t.translate += d;
                const auto& pw = node->parent->world; const auto Pt = transpose(pw.rotate);
                node->local.translate = mul(Pt, t.translate - pw.translate) / pw.scale; node->Update(update);
            }
            return true;
        };
        if (!std::isfinite(angle) || angle < 0.0005f) {
            if (shift()) for (std::size_t i = 0; i < nodes.size(); ++i) owned[i] = nodes[i] ? Owned{RE::NiPointer<RE::NiNode>(nodes[i]), L[i], nodes[i]->local} : Owned{};
            return;
        }
        angle = std::min(angle, maxAngle);
        const float before = err();
        const auto pivot = pivotPoint ? *pivotPoint : nodes[1] ? (nodes[0]->world.translate + nodes[1]->world.translate) * 0.5f : nodes[0]->world.translate;
        auto place = [&](float a) {
            const auto R = rodrigues(axis, sign ? a : -a);
            for (std::size_t i = 0; i < nodes.size(); ++i) {
                auto node = nodes[i]; if (!node) continue;
                const RE::NiTransform w = node->world;      // = P * L
                RE::NiTransform t; t.rotate = mul(R, w.rotate); t.translate = pivot + mul(R, w.translate - pivot); t.scale = w.scale;
                const auto Pt = transpose(P[i].rotate);
                RE::NiTransform l; l.rotate = mul(Pt, t.rotate); l.translate = mul(Pt, t.translate - P[i].translate) / P[i].scale; l.scale = L[i].scale;
                node->local = l; node->Update(update);
            }
        };
        place(angle);
        if (err() > before) {
            for (std::size_t i = 0; i < nodes.size(); ++i) if (nodes[i]) { nodes[i]->local = L[i]; nodes[i]->Update(update); }
            sign = !sign; place(angle); if (hazeDiagOn() && logs++ < 6) SKSE::log::info("Aim lock {}: rotation sign flipped", label);
        }
        shift();
        for (std::size_t i = 0; i < nodes.size(); ++i) owned[i] = nodes[i] ? Owned{RE::NiPointer<RE::NiNode>(nodes[i]), L[i], nodes[i]->local} : Owned{};
        if (hazeDiagOn() && logs < 12 && angle > 0.05f) { ++logs; SKSE::log::info("Aim lock {}: {}{} corrected {:.2f} deg -> {:.2f} deg", label, nodes[0]->name.c_str(), nodes[1] ? " + pair" : "", before * 57.2958f, err() * 57.2958f); }
    }
};
inline Lock firstLock, thirdLock;
// Before the engine's actor update: give the nodes their animated locals back if nothing rewrote them.
inline void restore() { firstLock.restore(); thirdLock.restore(); }
inline RE::NiNode* handsPivot(RE::NiAVObject* weapon, RE::NiAVObject* rootObj) {
    auto root = rootObj ? rootObj->AsNode() : nullptr; if (!root) return nullptr;
    auto l = root->GetObjectByName(RE::BSFixedString("NPC L Hand [LHnd]")), r = root->GetObjectByName(RE::BSFixedString("NPC R Hand [RHnd]"));
    for (auto n = weapon ? weapon->parent : nullptr; n && n != root; n = n->parent)
        if ((!l || descends(l, n)) && (!r || descends(r, n))) return n;
    return nullptr;
}
// Third person: both upper arms; the weapon must hang below one of them (that one comes first).
inline std::array<RE::NiNode*, 2> armPivots(RE::NiAVObject* weapon, RE::NiAVObject* rootObj) {
    auto root = rootObj ? rootObj->AsNode() : nullptr; if (!root) return {};
    auto l = root->GetObjectByName(RE::BSFixedString("NPC L UpperArm [LUar]")), r = root->GetObjectByName(RE::BSFixedString("NPC R UpperArm [RUar]"));
    auto ln = l ? l->AsNode() : nullptr; auto rn = r ? r->AsNode() : nullptr;
    if (!ln || !rn || !ln->parent || !rn->parent || descends(ln, rn) || descends(rn, ln)) return {};
    if (descends(weapon, rn)) return {rn, ln};
    if (descends(weapon, ln)) return {ln, rn};
    return {};
}
inline bool stageOf(RE::PlayerCharacter* p, const RE::TESForm* gun, const RE::NiPoint3& axis, Stage& s) {
    s.valid = false;
    auto cam = niCamera(); auto root = p ? p->Get3D(true) : nullptr; auto weapon = p ? weaponOf(p, gun, true) : nullptr;
    RE::NiPoint3 eye, f; if (!cam || !root || !weapon || !cameraRay(eye, f)) return false;
    auto line = mul(weapon->world.rotate, axis); if (line.Unitize() < .5f) return false;
    s = Stage{true, cam->world.rotate, root->world.rotate, std::acos(std::clamp(dot(line, f), -1.f, 1.f)) * 57.29578f};
    return true;
}
inline float rootTurnDeg(const Stage& a, const Stage& b) {   // the turn of the 1P root relative to the camera from a to b
    const auto ra = mul(transpose(a.cam), a.root), rb = mul(transpose(b.cam), b.root); const auto m = mul(transpose(ra), rb);
    return std::acos(std::clamp((m.entry[0][0] + m.entry[1][1] + m.entry[2][2] - 1.f) * .5f, -1.f, 1.f)) * 57.29578f;
}
// Main thread, after the engine's actor update. view: 0 first-person ADS, 9 third-person ADS, -1 none.
// sight: the pack sight line of the installed sight look (weapon model frame, unit), first person only.
inline void apply(RE::PlayerCharacter* p, int view, const RE::TESForm* gun, const std::array<float, 3>* sight = nullptr,
                  const std::array<float, 3>* sightShift = nullptr,   // calibrated parallel offset (gun model frame)
                  const std::array<float, 3>* sightRear = nullptr, float eyeRelief = 0.f,   // reference point + distance in front of the eye
                  float dt = 0.f,                                                            // easing time step
                  const RE::NiPoint3* eyeOverride = nullptr) {                               // the skeleton-based eye (first person)
    if (view != 0 || !sightRear) { firstLock.reliefRamp = 0.f; firstLock.reliefSet = false; firstLock.reliefLocal = {}; }
    if (!p || !gun || (view != 0 && view != 9)) return;
    const bool first = view == 0;
    if (first ? !firstEnabled : !thirdEnabled) return;
    auto& lock = first ? firstLock : thirdLock;
    auto weapon = weaponOf(p, gun, first); if (!weapon) return;
    auto root = p->Get3D(first);
    if (root != lock.cachedRoot || weapon != lock.cachedWeapon || !lock.holds(weapon, root)) {
        lock.cachedRoot = root; lock.cachedWeapon = weapon;
        const auto found = first ? std::array<RE::NiNode*, 2>{handsPivot(weapon, root), nullptr} : armPivots(weapon, root);
        for (std::size_t i = 0; i < found.size(); ++i) lock.cachedNodes[i].reset(found[i]);
    }
    const std::array<RE::NiNode*, 2> nodes{lock.cachedNodes[0].get(), lock.cachedNodes[1].get()}; if (!nodes[0] || !nodes[0]->parent || (nodes[1] && !nodes[1]->parent)) return;
    RE::NiPoint3 eye, forward; if (!cameraRay(eye, forward)) return;
    if (first && eyeOverride) eye = *eyeOverride;
    if (first) {
        const RE::NiPoint3 axis = sight ? RE::NiPoint3{(*sight)[0], (*sight)[1], (*sight)[2]} : RE::NiPoint3{0.f, 1.f, 0.f};
        // the sight line points along the camera ray (the predicted-direction branch was dead since).
        const RE::NiPoint3 want = forward;
        const RE::NiPoint3 shiftModel = sightShift ? RE::NiPoint3{(*sightShift)[0], (*sightShift)[1], (*sightShift)[2]} : RE::NiPoint3{};
        lock.turn(nodes, weapon, &eye, [&](RE::NiAVObject*) { return want; }, 0.45f, sight ? "1st sight line" : "1st", axis, sightShift ? &shiftModel : nullptr);
        // eye relief - the sight line's rear point exactly on the centre line, eyeRelief units ahead.
        if (sightRear && eyeRelief > 0.f) {
            const auto& w = weapon->world; const RE::NiPoint3 rm{(*sightRear)[0], (*sightRear)[1], (*sightRear)[2]};
            const RE::NiPoint3 rear = w.translate + mul(w.rotate, rm) * w.scale;
            const RE::NiPoint3 goal = eye + forward * std::clamp(eyeRelief, 3.f, 40.f);
            // pinned every frame again - this now runs after the camera update (cameraHooked), so the ray is this
            // frame's; the move eases in over ~0.15 s from the ADS entry only.
            const RE::NiPoint3 want = goal - rear;
            lock.reliefRamp = std::min(1.f, lock.reliefRamp + std::clamp(dt, 0.f, .1f) / .15f);
            if (std::isfinite(want.x) && std::isfinite(want.y) && std::isfinite(want.z) && want.Length() < 60.f) {
                const RE::NiPoint3 d = want * lock.reliefRamp;
                lock.move(nodes, d);
                static unsigned logs = 0;
                if (hazeDiagOn() && logs++ < 24 && (logs % 3) == 1) SKSE::log::info("Aim lock 1st eye relief {:.1f}: want ({:.2f}, {:.2f}, {:.2f}) ramp {:.2f}", eyeRelief, want.x, want.y, want.z, lock.reliefRamp);
            }
        }
        lock.markShown();   // (was lastApplied): after the eye-relief move - what is on the screen
        if(hazeDiagOn()) stageOf(p, gun, axis, stageLock);
    } else {
        const auto aim = eye + forward * 3000.f;            // the crosshair point the shot travels to
        lock.turn(nodes, weapon, nullptr, [&](RE::NiAVObject* w) { auto d = aim - w->world.translate; d.Unitize(); return d; }, 0.70f, "3rd");
        lock.markShown();   // (was lastApplied)
    }
}
// the first-person lock runs right after
// PlayerCamera::Update of the same frame (this frame's camera ray). request() keeps the update's arguments for the hook;
// third person, no view and a failed hook apply at once as before. Main thread only (both callers).
struct Deferred { bool armed = false; RE::PlayerCharacter* p = nullptr; const RE::TESForm* gun = nullptr;
                  std::optional<std::array<float, 3>> sight, shift, rear; float eyeRelief = 0.f, dt = 0.f; };
inline Deferred deferred;
inline bool cameraHooked = false;
inline unsigned checkLogs = 0;
// the first-person camera node of the skeleton ("Camera1st"), and the low-passed offset of the rendered camera from it.
inline RE::NiAVObject* cameraNode() {
    auto pc = RE::PlayerCamera::GetSingleton(); if (!pc) return nullptr;
    auto& state = pc->GetRuntimeData().cameraStates[RE::CameraStates::kFirstPerson]; if (!state) return nullptr;
    return static_cast<RE::FirstPersonState*>(state.get())->firstPersonCameraObj;
}
inline RE::NiPoint3 nodeOffset{}; inline bool nodeOffsetSet = false; inline float lastDt = 0.f; inline unsigned offsetLogs = 0;
inline RE::NiPoint3 standingOffset{}; inline bool standingOffsetSet = false;   // the last standing offset, kept across ADS entries
// V6 (the sight stays off while moving once it was off): "not moving" starts while the player still
// slides to a stop, and then the sample is one frame of that slide (the camera is a frame ahead of the skeleton), not an offset.
inline hazeAimStill::Gate stillGate;
// the rendered camera position of the last frame (camera hook) and the request it belongs to. The offset is taken in the
// next actor update against the camera node there - the skeleton then holds that same frame's final world (mixed
// frame n's camera with frame n-1's skeleton: one frame of movement leaked into the eye target while moving).
inline RE::NiPoint3 hookEye{}; inline std::uint64_t hookSerial = 0; inline bool hookEyeSet = false;
inline void request(RE::PlayerCharacter* p, int view, const RE::TESForm* gun, const std::array<float, 3>* sight = nullptr,
                    const std::array<float, 3>* sightShift = nullptr, const std::array<float, 3>* sightRear = nullptr,
                    float eyeRelief = 0.f, float dt = 0.f) {
    // armed for every 1P lock (the camera-hook turn); eye relief adds the sampling.
    deferred = Deferred{view == 0 && firstEnabled, p, gun, sight ? std::optional(*sight) : std::nullopt, sightShift ? std::optional(*sightShift) : std::nullopt,
                        sightRear ? std::optional(*sightRear) : std::nullopt, eyeRelief, dt};   // read by the camera hook (sampling only)
    lastDt = dt;
    if (view == 0 && sightRear && hookEyeSet && hookSerial == requestSerial) if (auto n = cameraNode()) {   // one frame's camera and skeleton
        const RE::NiPoint3 o = hookEye - n->world.translate;
        const auto& nw = n->world.translate;
        const bool moving = !stillGate.still({hookEye.x, hookEye.y, hookEye.z}, {nw.x, nw.y, nw.z}, dt) || (p && p->IsMoving());
        // learnt only while standing; frozen while moving (the camera spring / bob drift is not followed - the gun moves
        // with the skeleton as before, the eye-to-sight distance stays).
        if (o.Length() < 40.f && !moving) {
            if (!nodeOffsetSet) nodeOffset = o;
            else { const float k = 1.f - std::exp(-std::clamp(dt, 0.f, .1f) / .1f); nodeOffset = nodeOffset + (o - nodeOffset) * k; }
            nodeOffsetSet = true; standingOffset = nodeOffset; standingOffsetSet = true;
        } else if (o.Length() < 40.f && !nodeOffsetSet) {
            // (HazeTest: the 1P gun "sometimes" off the sight line while moving): ADS begun while moving
            // had no offset (zero = the skeleton camera node, 2-8 units off the rendered eye) until the player stood still. Seeded
            // from the last standing offset (else this frame's), then frozen while moving as before.
            nodeOffset = standingOffsetSet ? standingOffset : RE::NiPoint3{}; nodeOffsetSet = true;   // V6: never this frame's (up to 14 units of movement)
            if (hazeDiagOn() && offsetLogs < 8) { ++offsetLogs; SKSE::log::info("Aim lock 1st eye: ADS begun moving - offset seeded from {} ({:.2f}, {:.2f}, {:.2f})",
                standingOffsetSet ? "the last standing offset" : "zero", nodeOffset.x, nodeOffset.y, nodeOffset.z); }
        }
        if (hazeDiagOn() && offsetLogs < 8 && moving) { ++offsetLogs; SKSE::log::info("Aim lock 1st eye: camera node offset now ({:.2f}, {:.2f}, {:.2f}) used ({:.2f}, {:.2f}, {:.2f}) {}", o.x, o.y, o.z,
            nodeOffset.x, nodeOffset.y, nodeOffset.z, nodeOffsetSet ? "standing" : "none (zero)"); }
    }
    hookEyeSet = false;
    ++requestSerial;
    RE::NiPoint3 eye; const RE::NiPoint3* over = nullptr;
    if (view == 0 && sightRear) if (auto n = cameraNode()) {   // the skeleton camera node + the standing offset (zero before one)
        eye = n->world.translate + (nodeOffsetSet ? nodeOffset : RE::NiPoint3{}); over = &eye; }
    if (view != 0 || !sightRear) nodeOffsetSet = false;
    apply(p, view, gun, sight, sightShift, sightRear, eyeRelief, dt, over);
}
using CameraUpdate = void (*)(RE::PlayerCamera*);
inline CameraUpdate originalCameraUpdate = nullptr;
// what was rendered - the last lock's camera ray and reference, measured at the start of the next player update.
struct Rendered { bool valid = false; RE::NiPoint3 eye{}, forward{}; std::array<float, 3> rear{}; const RE::TESForm* gun = nullptr;
                  RE::NiPoint3 axis{0.f, 1.f, 0.f}; };   // the sight line axis
inline Rendered rendered;
inline unsigned renderedLogs = 0, refreshLogs = 0;
inline void measureRendered(RE::PlayerCharacter* p) {
    if(!hazeDiagOn()) return;
    if (!rendered.valid) return; rendered.valid = false;
    if (renderedLogs >= 24 || !p || !p->IsMoving()) return;
    static unsigned frames = 0; if ((++frames % 15) != 0) return;
    auto weapon = weaponOf(p, rendered.gun, true); if (!weapon) return;
    const auto& w = weapon->world; const RE::NiPoint3 rm{rendered.rear[0], rendered.rear[1], rendered.rear[2]};
    const RE::NiPoint3 v = w.translate + mul(w.rotate, rm) * w.scale - rendered.eye; const float along = v.Dot(rendered.forward);
    const RE::NiPoint3 perp = v - rendered.forward * along;
    ++renderedLogs; HAZE_DIAG_INFO("Aim lock 1st rendered (moving): reference {:.2f} ahead, {:.3f} off the centre line ({:.3f} deg)", along, perp.Length(),
                                    along > 0 ? std::atan2(perp.Length(), along) * 57.29578f : 0.f);
    Stage now; if (stageLock.valid && stageOf(p, rendered.gun, rendered.axis, now))
        HAZE_DIAG_INFO("Aim lock 1st stages (moving): line vs camera {:.2f} at the lock / {:.2f} after the camera update -> {:.2f} camera turn / {:.2f} rendered (deg); 1P root turn vs camera lock->camera {:.2f} lock->rendered {:.2f}",
                        stageLock.lineDeg, stageCamera.valid ? stageCamera.lineDeg : -1.f, hookAfterDeg, now.lineDeg,
                        stageCamera.valid ? rootTurnDeg(stageLock, stageCamera) : -1.f, rootTurnDeg(stageLock, now));
}
// (A4 log "line vs camera 0.00 at the lock / 1.16 after the camera update"): the lock in the actor update
// aims at the last frame's camera. Right after PlayerCamera::Update the 1P root is propagated (this frame's placement down to
// the weapon) and the sight line is turned once more onto this frame's camera ray - direction only, about the sight's rear
// point (eye relief: that point stays where put it) or the eye, at most 3 deg. Only the pivot this update's lock wrote and
// nobody rewrote; restore() / shownBy() follow the new local.
inline void cameraTurn(const Deferred& d, const RE::NiPoint3& sightAxis) {
    hookTurnDeg = hookAfterDeg = -1.f; stageCamera.valid = false;
    auto& lock = firstLock; auto pivot = lock.owned[0].node.get();
    if (!d.p || !pivot || !pivot->parent || lock.lastApplied != requestSerial || !same(pivot->local, lock.owned[0].written)) return;
    auto weapon = weaponOf(d.p, d.gun, true); auto root = d.p->Get3D(true);
    if (!weapon || !root || weapon != lock.cachedWeapon || !descends(weapon, pivot)) return;
    RE::NiUpdateData update{}; root->Update(update);
    if(hazeDiagOn()) stageOf(d.p, d.gun, sightAxis, stageCamera);   // after the camera update, propagated
    RE::NiPoint3 eye, forward; if (!cameraRay(eye, forward)) return;
    auto err = [&] { auto b = mul(weapon->world.rotate, sightAxis); b.Unitize(); return std::acos(std::clamp(dot(b, forward), -1.f, 1.f)); };
    auto line = mul(weapon->world.rotate, sightAxis); if (line.Unitize() < .5f) return;
    auto axis = cross(line, forward); const float s = axis.Unitize(); const float angle = std::atan2(s, dot(line, forward));
    hookTurnDeg = std::isfinite(angle) ? angle * 57.29578f : -1.f;
    if (!std::isfinite(angle) || angle < .0005f || angle > .0524f) return;
    const auto& w0 = weapon->world;
    const RE::NiPoint3 at = d.rear ? w0.translate + mul(w0.rotate, RE::NiPoint3{(*d.rear)[0], (*d.rear)[1], (*d.rear)[2]}) * w0.scale : eye;
    const RE::NiTransform L = pivot->local, Wp = pivot->world; const RE::NiTransform P = pivot->parent->world;
    if (!(P.scale > 0.f)) return;
    auto place = [&](float a) {
        const auto R = rodrigues(axis, a); const auto Pt = transpose(P.rotate);
        RE::NiTransform t; t.rotate = mul(R, Wp.rotate); t.translate = at + mul(R, Wp.translate - at); t.scale = Wp.scale;
        pivot->local.rotate = mul(Pt, t.rotate); pivot->local.translate = mul(Pt, t.translate - P.translate) / P.scale; pivot->local.scale = L.scale;
        pivot->Update(update);
    };
    place(lock.sign ? angle : -angle);
    if (err() > angle) place(lock.sign ? -angle : angle);
    if (err() > angle) { pivot->local = L; pivot->Update(update); return; }
    lock.owned[0].written = pivot->local; lock.shownWritten = pivot->local;
    hookAfterDeg = err() * 57.29578f;
    if (hazeDiagOn() && hookLogs < 12 && d.p->IsMoving() && angle > .002f) { ++hookLogs; SKSE::log::info("Aim lock 1st camera turn (moving): {:.2f} deg -> {:.2f} deg", hookTurnDeg, hookAfterDeg); }
}
inline void afterCamera();
inline void cameraUpdate(RE::PlayerCamera* camera) {
    static unsigned logs = 0;   // no C++ exception leaves the hook
    try { hazeCameraHold::before(camera); } catch (...) { hazeCameraHold::reset(); if (logs++ < 8) SKSE::log::error("Haze camera hold: exception before the camera update"); }
    originalCameraUpdate(camera);
    try { hazeCameraHold::after(camera); } catch (...) { hazeCameraHold::reset(); if (logs++ < 8) SKSE::log::error("Haze camera hold: exception after the camera update"); }
    if (!deferred.armed) return;
    try { afterCamera(); } catch (const std::exception& e) { if (logs++ < 8) SKSE::log::error("Haze camera hook: exception stopped: {}", e.what()); } catch (...) { if (logs++ < 8) SKSE::log::error("Haze camera hook: exception stopped"); }
}
inline void afterCamera() {
    const Deferred d = deferred; deferred.armed = false;
    {
        const RE::NiPoint3 axis = d.sight ? RE::NiPoint3{(*d.sight)[0], (*d.sight)[1], (*d.sight)[2]} : RE::NiPoint3{0.f, 1.f, 0.f};
        cameraTurn(d, axis);
    }
    // sample only - the rendered camera of this frame against the skeleton's camera node (the eye offset the lock
    // uses in the next actor update) and the reference for the rendered-alignment log. The lock itself stays in the update.
    RE::NiPoint3 eye, f; if (!d.rear || !cameraRay(eye, f)) return;
    hookEye = eye; hookSerial = requestSerial; hookEyeSet = true;   // the offset is taken in the next actor update
    const RE::NiPoint3 axis = d.sight ? RE::NiPoint3{(*d.sight)[0], (*d.sight)[1], (*d.sight)[2]} : RE::NiPoint3{0.f, 1.f, 0.f};
    rendered = Rendered{true, eye, f, *d.rear, d.gun, axis};   // stageCamera is taken in cameraTurn (propagated)
}
inline void installCameraHook() {
    REL::Relocation<std::uintptr_t> entry{RELOCATION_ID(hazeRuntime::cameraUpdateSE, hazeRuntime::cameraUpdateAE)};
    auto status = MH_Initialize(); if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) { SKSE::log::warn("Aim lock camera hook: MinHook init {}", static_cast<int>(status)); return; }
    status = MH_CreateHook(reinterpret_cast<void*>(entry.address()), reinterpret_cast<void*>(&cameraUpdate), reinterpret_cast<void**>(&originalCameraUpdate));
    if (status == MH_OK) {
        status = MH_EnableHook(reinterpret_cast<void*>(entry.address()));
        if (status != MH_OK) { MH_RemoveHook(reinterpret_cast<void*>(entry.address())); originalCameraUpdate = nullptr; }
    }
    cameraHooked = status == MH_OK && originalCameraUpdate;
    HAZE_DIAG_INFO("Aim lock 1st after the camera update: {} (status {})", cameraHooked ? "on" : "off - applied in the actor update", static_cast<int>(status));
}
// a first-person world point as the lock shows it. A shot is launched inside the engine update, while the hands pivot
// holds its raw animated local; the lock of the last update wrote `written` (what is on the screen). The point is carried
// from the raw pivot frame through parent x written. Nothing when the lock did not run in the last update, the model is not
// below the pivot, or the pivot already holds the written local.
// the third-person lock too (the weapon hangs below its first owned upper arm).
inline std::optional<RE::NiPoint3> shownBy(const Lock& lock, RE::NiAVObject* model, const RE::NiPoint3& world);
inline std::optional<RE::NiPoint3> shownFirst(RE::NiAVObject* model, const RE::NiPoint3& world) {
    if (auto s = shownBy(firstLock, model, world)) return s;
    return shownBy(thirdLock, model, world);
}
inline std::optional<RE::NiPoint3> shownBy(const Lock& lock, RE::NiAVObject* model, const RE::NiPoint3& world) {
    const auto pivot = lock.shownPivot.get();   // kept past restore()
    if (!pivot || !pivot->parent || !model || lock.lastApplied != requestSerial || !descends(model, pivot)) return std::nullopt;
    if (same(pivot->local, lock.shownWritten)) return std::nullopt;
    const auto& pw = pivot->world; const auto& par = pivot->parent->world; const auto& L = lock.shownWritten;
    if (!(pw.scale > 0.f) || !(par.scale > 0.f)) return std::nullopt;
    const RE::NiPoint3 rel = mul(transpose(pw.rotate), world - pw.translate) / pw.scale;
    const RE::NiPoint3 inParent = L.translate + mul(L.rotate, rel) * L.scale;
    const RE::NiPoint3 shown = par.translate + mul(par.rotate, inParent) * par.scale;
    if (!std::isfinite(shown.x) || !std::isfinite(shown.y) || !std::isfinite(shown.z) || (shown - world).Length() > 60.f) return std::nullopt;
    static unsigned logs = 0;
    if (hazeDiagOn() && logs++ < 12) SKSE::log::info("Muzzle shown: {} lock moves the shot start by ({:.2f}, {:.2f}, {:.2f})", &lock == &firstLock ? "first-person" : "third-person", shown.x - world.x, shown.y - world.y, shown.z - world.z);
    return shown;
}
}
