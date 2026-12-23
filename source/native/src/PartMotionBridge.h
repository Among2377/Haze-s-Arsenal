#pragma once
#include "PartMotion.h"
#include "DiagLog.h"
#include "WeaponVisuals.h"
#include "MagazineDropVisual.h"
#include "PackAudio.h"
#include "CoreView.h"
#include <SKSE/SKSE.h>

// P5d: the core side of the gun part motion player (PartMotion.h,; design
// section 7). Four connections:
//  resolve  equipped weapon -> its data file (Data/SKSE/Plugins/HazeArsenal/PartMotion/<pack>/<gun>.txt), by plugin
//           file + local FormID; a file whose FormID is still 0 (prototype) is taken when it is the only one of that
//           plugin (logged once) - the pack builder (P4) writes the FormID
//  model    the weapon root of each view (the player's gun uses the WNAM model in both); nodes are looked up in the FO4
//           look clones first (an installed receiver look carries its own moving parts), then the base model, then the
//           actor's skeleton of that view (additive layers such as NPC COM)
//  events   graph events of the player (tag + payload); "HazePartMotion.<clip>" or a data trigger starts a clip of the
//           current view
//  frame    after hazeWeaponVisuals::update (looks attached), before the magazine / casing visuals
// Player only; main thread only; nothing is saved. A weapon change, sheathe, death, view change or 3D rebuild puts the
// moved nodes back to rest.
// magazine ownership, from the data's gun line <haze|tracks>:
//  tracks  the clips own the magazine nodes (FO4 style: old and new magazine groups animated by the clips); the Haze
//          magazine display (hide / drop / hand copy / kept-out hiding) is off for that gun, the HazeMagVisual markers
//          still count for the rounds, sounds and cancel rules
//  haze    the Haze magazine display owns the magazine: a track on a MAGPIECE shape of the gun's pack magazine, or on a
//          node holding one, is not driven (logged)
//  A cancelled reload / cycle (stopRequested, set by the core cancel) stops the clip and puts its nodes back to rest.
//
//  layers   add / addloop clips (body layers) play on their own player beside the part clip of the view: a body recoil
//           layer and the bolt / trigger part clip of one shot run together (before, one replaced the other)
//  shot     shot(): one confirmed cartridge of the held gun (core finishChecked) starts the data's triggers "hazeshot",
//           "hazeshot.hip" / "hazeshot.ads" in the current view, once, synchronously. A graph annotation of that name
//           is ignored, so only a real shot (never a release HKX, a delayed event or a refused shot) can start them.
//  cues     the pack's CUE lines: a sound when a clip of that view passes the time (frame by frame, never scheduled):
//           a cancel / view change / swap / 3D rebuild stops the clip and with it every later cue of it
// bolt hold (pack BOLTHOLD / BOLTLAST): boltHeld is the core's state of the held gun
//           (hazeChamber::boltHeld). While held and no part clip plays in a view, that view's hold clip keeps the bolt
//           back; any other part clip owns the nodes while it plays. The last round's shot starts the BOLTLAST clip.
//           Nothing is saved: the state is re-derived after load / cancel / view change / 3D rebuild.
namespace hazePartMotionBridge {
using hazePartMotion::Pose;
inline hazePartMotion::Library library;
// a look clone standing in for a bound base node - it takes that node's clip pose (gun frame) and visibility.
struct StandIn { RE::NiPointer<RE::NiAVObject> clone; RE::NiTransform offset{}, place{}; };
struct ViewState { RE::NiPointer<RE::NiNode> root, actor; std::string looks; std::vector<RE::NiPointer<RE::NiAVObject>> nodes;
                   std::vector<StandIn> standIns;   // by node index (clone null = none)
                   std::vector<RE::NiPointer<RE::NiAVObject>> magazineNodes;   // fo4_magazine_motion look, first person: the clip-owned magazine nodes
                   bool magazineHidden = false;
                   std::vector<bool> body; };   // body[h] = a skeleton bone (layer), else a part of the weapon model
inline std::array<ViewState, 2> views;                 // [0] third person, [1] first person
inline std::array<hazePartMotion::Player, 2> players;   // part clips (rest / hold)
inline std::array<hazePartMotion::Player, 2> layers;    // body layers (add / addloop)
struct CueState { const hazePartMotion::Clip* clip = nullptr; float time = -1; std::uint64_t serial = 0; };
inline std::array<std::array<CueState, 2>, 2> cueStates{};   // [view][0 parts, 1 layer]
// the CUELOOP sound of the clip playing in a view (started once per clip start, shown view only).
struct LoopState { const hazePartMotion::Clip* clip = nullptr; std::uint64_t serial = 0; RE::BGSSoundDescriptorForm* descriptor = nullptr; RE::BSSoundHandle handle; bool on = false; };
inline std::array<std::array<LoopState, 2>, 2> loopStates{};
inline unsigned loopLogs = 0;
inline void stopLoop(LoopState& s) { if (s.on) s.handle.Stop(); s = {}; }
inline void stopLoops() { for (auto& v : loopStates) for (auto& s : v) stopLoop(s); }
inline std::array<std::array<std::uint64_t, 2>, 2> startSerial{};
inline const hazePack::Gun* cuePack = nullptr;          // the held gun's pack data (CUE lines)
inline unsigned shotLogs = 0, cueLogs = 0, refuseLogs = 0;
inline unsigned eventLogs = 0;   // per held gun, test builds
inline unsigned standInLogs = 0;   //
// what a body layer wrote this frame - put back before the engine update if nobody rewrote it.
struct LayerWrite { RE::NiPointer<RE::NiAVObject> node; RE::NiTransform original{}, written{}; };
inline std::vector<LayerWrite> layerWrites;
inline bool sameTransform(const RE::NiTransform& a, const RE::NiTransform& b) {
    for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) if (a.rotate.entry[i][j] != b.rotate.entry[i][j]) return false;
    return a.translate.x == b.translate.x && a.translate.y == b.translate.y && a.translate.z == b.translate.z && a.scale == b.scale;
}
// Main thread, right before the engine's actor update and before hazeAimLock::restore (the layer wrote after the aim lock).
inline void restoreLayers() {
    for (auto it = layerWrites.rbegin(); it != layerWrites.rend(); ++it) if (it->node && sameTransform(it->node->local, it->written)) it->node->local = it->original;
    layerWrites.clear();
}
inline const hazePartMotion::Gun* gun = nullptr;
inline const RE::TESForm* gunWeapon = nullptr;
inline bool lastFirst = false;
inline unsigned fallbackLogs = 0;
inline std::atomic_bool lookMagazine1P{false};
inline std::atomic_bool lookMagazineOut{false};   // the magazine is out (cancelled reload) and no reload runs - hide those nodes   // the installed look has fo4_magazine_motion - first person tracks own the magazine
inline std::vector<RE::BSFixedString> hazeMagazineShapes;   // magazine haze - MAGPIECE shapes the clips leave alone
inline unsigned magazineSkipLogs = 0;
inline std::atomic<std::uint64_t> actionGeneration{0};   // the plugin's reload / cycle action generation
inline std::atomic_bool stopRequested{false};               // a running reload / cycle was cancelled
inline std::atomic_bool holdRequested{false};               // a completed tube load owes an action - freeze the part clips
// is o culled by Haze right now (a look / MAGDROP hide, the kept-out magazine)? Then its rest is "shown".
inline bool hazeCulled(const RE::NiAVObject* o);
inline constexpr std::string_view shotEvent = "hazeshot", shotEventHip = "hazeshot.hip", shotEventAds = "hazeshot.ads";
inline bool boltHeld = false;                                // the held gun's bolt is locked back (core, per frame)
inline bool boltRefused = false;                             // its hold clip is missing / moves a body bone
inline unsigned boltLogs = 0;

// P2: every trigger event of the library, sorted (the graph sink tests each player event against it)
inline std::vector<std::string> triggerEvents;
inline void init() {
    library = {};
    const auto n = library.loadDirectory("Data/SKSE/Plugins/HazeArsenal/PartMotion");
    triggerEvents.clear();
    for (const auto& g : library.guns) for (const auto& t : g.triggers) triggerEvents.push_back(t.event);
    std::sort(triggerEvents.begin(), triggerEvents.end()); triggerEvents.erase(std::unique(triggerEvents.begin(), triggerEvents.end()), triggerEvents.end());
    SKSE::log::info("Part motion: {} gun file(s) loaded, {} rejected", n, library.errors.size());
    for (const auto& e : library.errors) SKSE::log::warn("Part motion rejected: {}", e);
}
inline Pose poseFrom(const RE::NiTransform& l, bool visible) {   // a pose from a transform (the layer's pre-write pose)
    Pose p; const auto& m = l.rotate.entry;
    p.t = {l.translate.x, l.translate.y, l.translate.z}; p.s = l.scale; p.visible = visible;
    const float tr = m[0][0] + m[1][1] + m[2][2];   // rotation matrix -> quaternion (x y z w), the inverse of hazeMagazineDrop::matrix
    if (tr > 0) { const float s = std::sqrt(tr + 1.f) * 2.f; p.q = {(m[2][1] - m[1][2]) / s, (m[0][2] - m[2][0]) / s, (m[1][0] - m[0][1]) / s, .25f * s}; }
    else if (m[0][0] > m[1][1] && m[0][0] > m[2][2]) { const float s = std::sqrt(1.f + m[0][0] - m[1][1] - m[2][2]) * 2.f; p.q = {.25f * s, (m[0][1] + m[1][0]) / s, (m[0][2] + m[2][0]) / s, (m[2][1] - m[1][2]) / s}; }
    else if (m[1][1] > m[2][2]) { const float s = std::sqrt(1.f + m[1][1] - m[0][0] - m[2][2]) * 2.f; p.q = {(m[0][1] + m[1][0]) / s, .25f * s, (m[1][2] + m[2][1]) / s, (m[0][2] - m[2][0]) / s}; }
    else { const float s = std::sqrt(1.f + m[2][2] - m[0][0] - m[1][1]) * 2.f; p.q = {(m[0][2] + m[2][0]) / s, (m[1][2] + m[2][1]) / s, .25f * s, (m[1][0] - m[0][1]) / s}; }
    return p;
}
inline Pose poseOf(const RE::NiAVObject* o) { return poseFrom(o->local, !o->GetAppCulled()); }
inline RE::NiAVObject* looksOf(RE::NiNode* root) {
    if (!root) return nullptr;
    for (auto& c : root->GetChildren()) if (c && c->name.c_str() && std::string_view(c->name.c_str()).starts_with(hazeWeaponVisuals::looksPrefix)) return c.get();
    return nullptr;
}
// the shown look clone that stands in for base node `name` - a look
// at the gun root (in the looks container) whose position hides `name` and which has no node of that name itself (G36 drum
// / 60 rounds over WeaponMagazine). nullptr = none.
inline RE::NiAVObject* standIn(RE::NiNode* root, const RE::TESForm* w, std::string_view name) {
    const auto* g = w ? hazeRegistry::packModel(w) : nullptr; if (!g || !g->ext) return nullptr;
    auto looks = looksOf(root); auto node = looks ? looks->AsNode() : nullptr; if (!node) return nullptr;
    for (auto& c : node->GetChildren()) {
        if (!c || !c->name.c_str()) continue; std::string_view n(c->name.c_str());
        if (!n.starts_with(hazeWeaponVisuals::lookPrefix)) continue; n.remove_prefix(hazeWeaponVisuals::lookPrefix.size());
        const auto bar = n.find('|'); if (bar == std::string_view::npos) continue; const auto pos = n.substr(0, bar);
        for (const auto& p : g->ext->positions) if (p.id == pos && std::find(p.hides.begin(), p.hides.end(), name) != p.hides.end()) return c.get();
    }
    return nullptr;
}
struct Binder {
    ViewState* v;
    std::optional<int> find(std::string_view name) {
        const RE::BSFixedString key(std::string(name).c_str()); RE::NiAVObject* o = nullptr;
        if (auto looks = looksOf(v->root.get())) o = looks->GetObjectByName(key);
        if (!o && v->root) o = hazeWeaponVisuals::findBase(v->root.get(), key);
        bool weaponModel = o != nullptr, ancestor = false, skeleton = false;
        if (!o && v->actor) if ((o = v->actor->GetObjectByName(key))) {   // F01: under this view's actor
            weaponModel = v->root && hazeWeaponVisuals::descends(o, v->root.get());
            ancestor = v->root && hazeWeaponVisuals::descends(v->root.get(), o);
            skeleton = o->AsNode() && std::string_view(o->name.c_str() ? o->name.c_str() : "").starts_with("NPC ");
        }
        if (!o) return std::nullopt;
        const RE::BSFixedString* holding = nullptr;
        if (weaponModel) for (const auto& s : hazeMagazineShapes) if (hazeWeaponVisuals::findBase(o, s)) { holding = &s; break; }
        if (holding && v == &views[1] && lookMagazine1P.load()) {   // the look's clips own it; remember it for the out state
            if (std::find_if(v->magazineNodes.begin(), v->magazineNodes.end(), [&](const auto& n) { return n.get() == o; }) == v->magazineNodes.end()) v->magazineNodes.emplace_back(o);
            holding = nullptr;
        }
        switch (hazePartMotion::trackOwner(weaponModel, ancestor, skeleton, holding != nullptr)) {
        case hazePartMotion::TrackOwner::magazine:   // magazine haze (weapon model only)
            if (magazineSkipLogs++ < 8) HAZE_DIAG_INFO("Part motion: track '{}' left to the Haze magazine visual (magazine haze, holds {})", name, holding->c_str());
            return std::nullopt;
        case hazePartMotion::TrackOwner::refused:
            if (refuseLogs++ < 8) HAZE_DIAG_INFO("Part motion: track '{}' refused - under the actor but not a skeleton bone of this view (IED / other object)", name);
            return std::nullopt;
        default: break;
        }
        v->nodes.emplace_back(o); v->body.push_back(!weaponModel);
        {   // a look clone standing in for this base node follows its clip pose and visibility
            // F4: not when the bound node is inside that clone (the clone carries it already)
            StandIn s; if (weaponModel && v->root && o->parent) if (auto c = standIn(v->root.get(), gunWeapon, name); c && !hazeWeaponVisuals::descends(o, c)) {
                const auto gunOf = v->root->world.Invert(); const RE::NiTransform node = gunOf * (o->parent->world * o->local);
                const RE::NiTransform clone = gunOf * c->world;
                s.clone.reset(c); s.place = c->local; s.offset = node.Invert() * clone;
                if (standInLogs++ < 8) HAZE_DIAG_INFO("Part motion: track '{}' also moves the look {} (it stands in for that node)", name, c->name.c_str());
            }
            v->standIns.resize(v->nodes.size()); v->standIns.back() = std::move(s);
        }
        return static_cast<int>(v->nodes.size() - 1);
    }
    Pose rest(int h) { const auto* o = v->nodes[static_cast<std::size_t>(h)].get(); Pose r = poseOf(o); if (!r.visible && hazeCulled(o)) r.visible = true;
        if (const auto hi = static_cast<std::size_t>(h); hi < v->standIns.size() && v->standIns[hi].clone) r.visible = !v->standIns[hi].clone->GetAppCulled();   // the look's own
        return r; }
    Pose current(int h) { return poseOf(v->nodes[static_cast<std::size_t>(h)].get()); }
    void set(int h, const Pose& p) {
        auto o = v->nodes[static_cast<std::size_t>(h)].get(); if (!o) return;
        o->local.translate = {p.t[0], p.t[1], p.t[2]};
        o->local.rotate = hazeMagazineDrop::matrix(hazeMagazineDrop::Quat{p.q[0], p.q[1], p.q[2], p.q[3]});
        o->local.scale = p.s;
        const auto hi = static_cast<std::size_t>(h);
        if (hi < v->standIns.size() && v->standIns[hi].clone && v->root && o->parent) {   // the base node stays hidden
            auto& s = v->standIns[hi]; auto c = s.clone.get();
            const RE::NiTransform node = v->root->world.Invert() * (o->parent->world * o->local);
            const RE::NiTransform parent = c->parent ? v->root->world.Invert() * c->parent->world : RE::NiTransform{};
            c->local = parent.Invert() * (node * s.offset);
            if (p.hasVisible && c->GetAppCulled() == p.visible) c->SetAppCulled(!p.visible);
            return;
        }
        if (p.hasVisible && o->GetAppCulled() == p.visible) o->SetAppCulled(!p.visible);   // engine applies world transforms in its own update (v tracks only)
    }
    bool isBody(int h) const { return static_cast<std::size_t>(h) < v->body.size() && v->body[static_cast<std::size_t>(h)]; }
};
// the binder of the body layer player. current() = this frame's pose before any layer write (the
// animation's, or the aim lock's), so a start and an update in one frame never add the delta twice; set() records the write.
struct LayerWriter : Binder {
    LayerWrite* record(RE::NiAVObject* o) { for (auto& w : layerWrites) if (w.node.get() == o) return &w; return nullptr; }
    Pose current(int h) {
        auto o = v->nodes[static_cast<std::size_t>(h)].get();
        if (auto w = record(o); w && sameTransform(o->local, w->written)) return poseFrom(w->original, !o->GetAppCulled());
        return poseOf(o);
    }
    void set(int h, const Pose& p) {
        auto o = v->nodes[static_cast<std::size_t>(h)].get(); if (!o) return;
        auto w = record(o);
        if (!w || !sameTransform(o->local, w->written)) { if (!w) { layerWrites.push_back({RE::NiPointer<RE::NiAVObject>(o), o->local, {}}); w = &layerWrites.back(); } else w->original = o->local; }
        Binder::set(h, p); w->written = o->local;
    }
};
inline constexpr std::string_view corePack = "Haze_Arsenal";   // the pack name of the core's own motion files
inline const hazePartMotion::Gun* resolveUncached(const RE::TESObjectWEAP* w) {
    auto file = w ? w->GetFile(0) : nullptr; if (!file) return nullptr;
    // a core gun moves parts only when a pack replaced its model (an accepted REPLACE).
    // or its own first-person data (HazeCoreView.txt) comes with a motion file of the core (pack name Haze_Arsenal).
    const auto coreSlot = hazeRegistry::slotOf(w); const bool core = coreSlot && *coreSlot < hazeRegistry::originals;
    if (core && !hazePacks::replacedSlot(*coreSlot)) {
        if (!hazeCoreView::of(w)) return nullptr;
        for (const auto& g : library.guns) if (g.pack == corePack && g.formId == w->GetLocalFormID()) return &g;
        return nullptr;
    }
    if (core) for (const auto& g : library.guns) if (g.pack != corePack && g.plugin == hazePartMotion::lower(file->fileName) && g.formId == w->GetLocalFormID()) return &g;
    const std::string plugin = file->fileName;
    if (auto g = library.find(plugin, w->GetLocalFormID(), w->GetFormEditorID())) return g;
    const hazePartMotion::Gun* only = nullptr; unsigned n = 0; const auto lowered = hazePartMotion::lower(plugin);   // P1: once
    for (const auto& g : library.guns) if (g.plugin == lowered && !g.formId) { only = &g; ++n; }
    if (n == 1) { if (fallbackLogs++ < 4) SKSE::log::info("Part motion: {} has FormID 0 in its data; used for {:08X} (the only file of {})", only->id, w->GetFormID(), plugin); return only; }
    return nullptr;
}
// P1: resolve() ran every frame for any drawn weapon; the library and the accepted REPLACEs are fixed after data
// load, so the answer per weapon is memoised (main thread only: update() and Update.inl). Dropped when the library changes size.
inline const hazePartMotion::Gun* resolve(const RE::TESObjectWEAP* w) {
    static const RE::TESObjectWEAP* lastWeapon = nullptr; static const hazePartMotion::Gun* lastGun = nullptr;
    static std::size_t lastSize = static_cast<std::size_t>(-1); static bool valid = false;
    if (valid && w == lastWeapon && lastSize == library.guns.size()) return lastGun;
    lastGun = resolveUncached(w); lastWeapon = w; lastSize = library.guns.size(); valid = true;
    return lastGun;
}
// the clips of this weapon own its magazine (gun line "tracks").
inline bool ownsMagazine(const RE::TESObjectWEAP* w) { const auto* g = library.guns.empty() ? nullptr : resolve(w); return g && g->magazine == hazePartMotion::Magazine::tracks; }
inline void interruptAll() {
    for (std::size_t v = 0; v < views.size(); ++v) { Binder b{&views[v]}; LayerWriter lw{{&views[v]}}; if (views[v].root) { players[v].interrupt(b); layers[v].interrupt(lw); } views[v] = {}; }
    for (auto& v : cueStates) v = {};
    stopLoops(); hazePackAudio::stopAll();   // no cue sound outlives its gun / view binding
}
// Start a clip of view v on the player its end mode belongs to. Returns whether it started (
// a clip none of whose nodes binds does not start). kind: 0 part clip, 1 body layer.
inline bool startClipAs(std::size_t v, hazePartMotion::View view, std::string_view id, std::size_t* kind, float rate) {   // rate
    const auto* c = gun ? gun->clip(view, hazePartMotion::lower(id)) : nullptr; if (!c) return false;
    const std::size_t k = hazePartMotion::layerOf(*c); if (kind) *kind = k;
    Binder b{&views[v]}; LayerWriter lw{{&views[v]}};
    // (v14 A3): while the bolt is held, a clip that does not drive the held node leaves it held open
    const bool keep = boltHeld && cuePack && cuePack->boltHold && !boltRefused;
    // a clip the pack has CUE lines for in this view starts even without a bound node (sound-only clips).
    bool cued = false;
    if (cuePack) for (const auto& q : cuePack->cues) if (q.first == (v == 1) && q.clip == c->id) { cued = true; break; }
    const bool ok = k ? layers[v].start(view, id, rate, lw) : players[v].start(view, id, rate, b, keep, cued);
    if (ok && cued && hazeDiagOn() && eventLogs++ < 24 && !players[v].anyDriven([](int) { return true; }) && !k)
        HAZE_DIAG_INFO("Part motion: clip {} {} plays its CUEs only (no node of it on this model)", v ? "1p" : "3p", c->id);
    if (ok) ++startSerial[v][k];
    else if (refuseLogs++ < 16) HAZE_DIAG_INFO("Part motion: clip {} {} not started - none of its nodes is on this model", v ? "1p" : "3p", c->id);
    return ok;
}
// (R3, U4 '가'): the spin phase of the held SPINUP gun (plugin, main thread) -> its part
// clips spinup (the spin-up time), spinloop (end loop, own speed), spindown (the spin-down time). A phase change or a
// re-bound view starts the clip of the phase from the spin reached. Idle starts nothing (a spin-down clip ends itself).
inline std::atomic<int> spinPhase{0};
inline std::atomic<float> spinTime{0}, spinLength{0};
inline std::atomic<std::uint64_t> spinSerial{0};
inline std::array<std::uint64_t, 2> spinSeen{};
inline constexpr std::array<std::string_view, 4> spinClips{"", "spinup", "spinloop", "spindown"};
// (MODPARTCLIP): the clip an installed look of the held pack gun starts in place of `id` in view v
// (the first position in group order with an installed look wins), else id. Spin clips keep their names (the spin code
// tells them apart by id).
inline std::string_view partClipOf(std::size_t v, std::string_view id) {
    if (!cuePack || !cuePack->ext || !gunWeapon || id == spinClips[1] || id == spinClips[2] || id == spinClips[3]) return id;
    const auto a = std::atomic_load(&hazeModRuntime::published);
    if (!a || !a->id || a->weapon != gunWeapon->GetFormID()) return id;
    const auto to = hazePack::lookPartClip(*cuePack->ext, a->looks, v == 1, hazePartMotion::lower(id));
    return to.empty() ? id : to;
}
inline unsigned partClipLogs = 0;
// Start a clip (MODPARTCLIP applied): the replacement first; one the motion data lacks or that binds no node -> the original.
inline bool startClip(std::size_t v, hazePartMotion::View view, std::string_view id, std::size_t* kind = nullptr, float rate = 1.f) {
    const auto to = partClipOf(v, id);
    if (to != id) {
        if (startClipAs(v, view, to, kind, rate)) {
            if (hazeDiagOn() && partClipLogs++ < 24) SKSE::log::info("Part motion: look clip {} {} -> {}", v ? "1p" : "3p", id, to);
            return true;
        }
        if (partClipLogs++ < 24) SKSE::log::warn("Part motion: look clip {} {} -> {} not started - the original clip instead", v ? "1p" : "3p", id, to);
    }
    return startClipAs(v, view, id, kind, rate);
}
inline void spinClip(std::size_t v, Binder& b) {
    const auto serial = spinSerial.load(std::memory_order_acquire); if (serial == spinSeen[v]) return; spinSeen[v] = serial;
    // S1: idle / a phase without its clip ends a spin-up / loop clip still playing (it would turn on)
    auto stopSpin = [&] { if (const auto* cur = players[v].current(); cur && (cur->id == spinClips[1] || cur->id == spinClips[2])) players[v].interrupt(b); };
    const int phase = spinPhase.load(); if (phase <= 0 || phase > 3 || !gun) { stopSpin(); return; }
    const auto view = v ? hazePartMotion::View::first : hazePartMotion::View::third;
    const auto* c = gun->clip(view, spinClips[static_cast<std::size_t>(phase)]); if (!c) { stopSpin(); return; }
    const float len = spinLength.load(), dur = c->duration(), t = spinTime.load();
    const bool timed = c->end != hazePartMotion::End::loop && len > 0 && dur > 0;   // up / down: the clip spans the phase
    if (!startClip(v, view, c->id, nullptr, timed ? dur / len : 1.f)) return;
    if (t > 0 && hazePartMotion::layerOf(*c) == 0) players[v].seek(timed ? t / len * dur : t, b);
}
// The CUE lines of the clip the player of view v / kind k played this frame, from the last checked time to now.
inline void cues(RE::PlayerCharacter* p, std::size_t v, std::size_t k, const hazePartMotion::Clip* before, const hazePartMotion::Player& pl) {
    auto& s = cueStates[v][k];
    const auto* now = pl.current();
    if (before != s.clip || startSerial[v][k] != s.serial) { s.clip = before; s.time = -1; s.serial = startSerial[v][k]; }   // a new start: from 0
    if (!cuePack || cuePack->cues.empty() || !s.clip) { if (now != s.clip) s = {now, -1, startSerial[v][k]}; return; }
    const float t = now == s.clip ? pl.clipTime() : s.clip->duration();   // finished this frame: up to its end
    const bool wrapped = now == s.clip && t < s.time;                    // an addloop clip passed its end: tail, then head
    for (const auto& c : cuePack->cues) if (c.kind != hazePack::cueLoop && c.first == (v == 1) && c.clip == s.clip->id &&
                                            hazePartMotion::cueDue(s.time, t, wrapped, c.time)) {
        auto* d = hazePackAudio::resolve(c.sound);
        if (c.kind == hazePack::cueStop) {   // FO4 SoundStop - the tracked cues and a loop of that sound
            unsigned n = hazePackAudio::stop(d);
            for (auto& vv : loopStates) for (auto& ls : vv) if (ls.on && ls.descriptor == d) { ls.handle.Stop(); ls.on = false; ++n; }   // keeps its clip: no restart
            if (cueLogs++ < 24) HAZE_DIAG_INFO("Part motion cue stop: {} {} {:.3f}s {} {:06X} stopped={}", v ? "1p" : "3p", c.clip, c.time, c.sound.plugin, c.sound.local, n);
            continue;
        }
        const bool played = hazePackAudio::play(p, d, true);
        if (cueLogs++ < 24) HAZE_DIAG_INFO("Part motion cue: {} {} {:.3f}s {} {:06X} played={}", v ? "1p" : "3p", c.clip, c.time, c.sound.plugin, c.sound.local, played);
    }
    s.time = t;
    if (now != s.clip) s = {now, -1, startSerial[v][k]};
}
// level-triggered - the shown view's playing clip with a CUELOOP line has its sound on, started once per clip start
// (startSerial); anything else stops it.
inline void loops(RE::PlayerCharacter* p, std::size_t v, std::size_t k, const hazePartMotion::Clip* now, bool shown) {
    auto& s = loopStates[v][k];
    const hazePack::Cue* want = nullptr;
    if (shown && now && cuePack) for (const auto& c : cuePack->cues) if (c.kind == hazePack::cueLoop && c.first == (v == 1) && c.clip == now->id) { want = &c; break; }
    if (!want || s.clip != now || s.serial != startSerial[v][k]) { if (s.clip && s.on && loopLogs < 24) { ++loopLogs; HAZE_DIAG_INFO("Part motion cue loop stopped: {} {}", v ? "1p" : "3p", s.clip->id); } stopLoop(s); }
    if (!want || s.clip) return;
    s.clip = now; s.serial = startSerial[v][k]; s.descriptor = hazePackAudio::resolve(want->sound);
    s.on = hazePackAudio::start(p, s.descriptor, s.handle);
    if (loopLogs < 24) { ++loopLogs; HAZE_DIAG_INFO("Part motion cue loop: {} {} {} {:06X} played={}", v ? "1p" : "3p", now->id, want->sound.plugin, want->sound.local, s.on); }
}
// (v14 A6): one graph event that arrived before the gun / view was bound
inline std::string pendingTag, pendingPayload; inline float pendingAge = 0;
inline std::uint64_t pendingGeneration = 0;   // and when the action changed
inline hazeModRuntime::EventStamp pendingStamp;   // the replay is dropped when the held gun / session changed
inline void event(std::string_view tag, std::string_view payload);
inline RE::NiNode* weaponRoot(RE::PlayerCharacter* p, const RE::TESForm* weapon, bool first) {
    const auto& biped = p->GetBiped(first); if (!biped) return nullptr;
    for (auto i = static_cast<int>(RE::BIPED_OBJECTS::kHandToHandMelee); i < static_cast<int>(RE::BIPED_OBJECTS::kTotal); ++i) {
        auto& o = biped->objects[i]; auto root = o.partClone ? o.partClone->AsNode() : nullptr;
        if (root && o.item == weapon && hazeWeaponVisuals::descends(root, p->Get3D(first))) return root;
    }
    return nullptr;
}
// a hold / last clip moves weapon-model nodes only; one that drove a body bone is stopped (true).
inline bool movesBody(std::size_t v, Binder& b) {
    if (!players[v].anyDriven([&](int h) { return b.isBody(h); })) return false;
    players[v].interrupt(b);
    if (boltLogs++ < 16) SKSE::log::warn("Bolt hold: clip of {} moves a body bone - stopped (weapon-model nodes only)", v ? "1p" : "3p");
    return true;
}
inline void holdBolt(std::size_t v, Binder& b) {
    if (!cuePack || !cuePack->boltHold || boltRefused) return;
    const auto& id = cuePack->boltHoldClip[v];
    if (id.empty()) return;
    const auto* cur = players[v].current();
    if (boltHeld && !cur) {
        const auto view = v ? hazePartMotion::View::first : hazePartMotion::View::third;
        if (!startClip(v, view, id) || movesBody(v, b)) {
            boltRefused = true;
            if (boltLogs++ < 16) SKSE::log::warn("Bolt hold: hold clip {} {} missing / not bindable - the default motion stays", v ? "1p" : "3p", id);
        } else if (boltLogs++ < 16) HAZE_DIAG_INFO("Bolt hold: {} held open ({})", v ? "1p" : "3p", id);
    } else if (!boltHeld && cur && (cur->id == id || cur->id == partClipOf(v, id))) {   // a MODPARTCLIP hold clip
        players[v].interrupt(b);
        if (boltLogs++ < 16) HAZE_DIAG_INFO("Bolt hold: {} closed (model pose)", v ? "1p" : "3p");
    }
}
// Per frame, main thread, after the look clones are attached. dt = game seconds (0 while paused).
inline void update(RE::PlayerCharacter* p, float dt) {
    const auto main = RE::Main::GetSingleton(); if (!main || main->threadID != GetCurrentThreadId() || !p || library.guns.empty()) return;
    auto item = p->GetEquippedObject(false); auto w = item ? item->As<RE::TESObjectWEAP>() : nullptr;
    // (v14 A6): also while drawing - the draw clip's part motion (fp_equip) and CUEs
    const auto ws = p->AsActorState()->GetWeaponState();
    const bool drawing = ws == RE::WEAPON_STATE::kWantToDraw || ws == RE::WEAPON_STATE::kDrawing;
    const bool active = w && (p->IsWeaponDrawn() || drawing) && !p->IsDead();
    const auto g = active ? resolve(w) : nullptr;
    auto camera = RE::PlayerCamera::GetSingleton(); const bool first = camera && camera->IsInFirstPerson();
    if (w != gunWeapon) { cueLogs = refuseLogs = shotLogs = eventLogs = loopLogs = 0; }   // log budgets per held gun
    if (w != gunWeapon || g != gun || first != lastFirst) { interruptAll(); spinSeen = {}; gun = g; gunWeapon = w; lastFirst = first; for (auto& pl : players) { ViewState none{}; Binder b{&none}; pl.bind(gun, b); }
        for (auto& pl : layers) { ViewState none{}; Binder b{&none}; pl.bind(gun, b); }
        cuePack = g ? hazeRegistry::packModel(w) : nullptr;
        boltRefused = false;
        hazeMagazineShapes.clear();   // magazine haze + a pack magazine - its shapes stay with the Haze display
        if (gun && gun->magazine == hazePartMotion::Magazine::haze) if (const auto* pg = hazeRegistry::packModel(w); pg && pg->magazine)
            for (const auto& pc : pg->magazine->pieces) hazeMagazineShapes.emplace_back(pc.shape.c_str());
    }
    static bool lastLookMagazine = false;   // the magazine ownership of the first-person view changed - rebind it
    if (const bool lm = lookMagazine1P.load(); lm != lastLookMagazine) { lastLookMagazine = lm; interruptAll(); }
    if (stopRequested.exchange(false)) { interruptAll(); holdRequested = false; pendingTag.clear(); pendingPayload.clear(); }   // a cancel drops the replay   // cancelled reload / cycle - nodes back to rest, rebound below
    else if (holdRequested.exchange(false)) {   // the next part clip (afterload / lever) takes the nodes from here
        for (std::size_t v = 0; v < views.size(); ++v) if (views[v].root) { LayerWriter lw{{&views[v]}}; players[v].freeze(); layers[v].interrupt(lw); }
        if (hazeDiagOn() && eventLogs++ < 24) SKSE::log::info("Part motion: load closed with an owed action - part clips held where they are");
    }
    if (!pendingTag.empty()) {   // an event that came before the view was bound, replayed once bound (0.3 s at most)
        pendingAge += std::max(0.f, dt);
        const std::size_t cv = first ? 1 : 0;
        if (!(pendingStamp == hazeModRuntime::stamp()) || pendingGeneration != actionGeneration.load(std::memory_order_acquire)) {
            if (hazeDiagOn() && eventLogs++ < 24) SKSE::log::info("Part motion event {} dropped: held gun / session / action changed while pending", pendingTag);
            pendingTag.clear(); pendingPayload.clear(); }
        else if (gun && views[cv].root) { const auto t = std::move(pendingTag), pl = std::move(pendingPayload); pendingTag.clear(); pendingPayload.clear(); event(t, pl); }
        else if (pendingAge > .3f) {
            if (hazeDiagOn() && eventLogs++ < 24) SKSE::log::info("Part motion event {} dropped after 0.3 s (gun {} / view not bound)", pendingTag, gun ? gun->id.c_str() : "-");
            pendingTag.clear(); pendingPayload.clear(); }
    }
    if (!gun) { stopLoops(); return; }
    for (std::size_t v = 0; v < views.size(); ++v) {
        auto root = weaponRoot(p, w, v == 1);
        auto looks = looksOf(root);
        const std::string sig = looks && looks->name.c_str() ? looks->name.c_str() : "";
        auto& st = views[v];
        if (root != st.root.get() || sig != st.looks) {
            if (hazeDiagOn() && st.root && players[v].playing() && eventLogs++ < 24)   // a playing clip cut by a model / look change
                HAZE_DIAG_INFO("Part motion: {} clip {} stopped - the weapon model / looks changed", v ? "1p" : "3p", players[v].current() ? players[v].current()->id : "?");
            if (st.root) { Binder old{&st}; LayerWriter oldLayer{{&st}}; players[v].interrupt(old); layers[v].interrupt(oldLayer); }
            cueStates[v] = {}; spinSeen[v] = 0;   // the spin clip again on the new binding
            st = {}; st.root.reset(root); st.looks = sig; st.actor.reset(p->Get3D(v == 1) ? p->Get3D(v == 1)->AsNode() : nullptr);
            boltRefused = false;   // a new model / look may carry the bolt node
            Binder b{&st}; LayerWriter lw{{&st}}; players[v].bind(gun, b); layers[v].bind(gun, lw);
        }
        if (!st.root) { stopLoop(loopStates[v][0]); stopLoop(loopStates[v][1]); continue; }
        Binder b{&st}; LayerWriter lw{{&st}};
        spinClip(v, b);
        const auto* before = players[v].current(); players[v].update(dt, b); cues(p, v, 0, before, players[v]);
        loops(p, v, 0, players[v].playing() ? players[v].current() : nullptr, v == (first ? 1u : 0u));   // F3: a held / frozen clip has ended
        holdBolt(v, b);   // after the part clip, so an ending clip hands over in this update
        if (v == 1) {   // an fo4_magazine_motion look with its magazine out shows no magazine (the clip put it back at rest)
            const bool hide = lookMagazine1P.load() && lookMagazineOut.load() && !players[v].playing();
            if (hide || st.magazineHidden) for (auto& n : st.magazineNodes) if (n && n->GetAppCulled() != hide) n->SetAppCulled(hide);
            st.magazineHidden = hide;
        }
        const std::size_t writesBefore = layerWrites.size();
        const auto* layerBefore = layers[v].current(); layers[v].update(dt, lw); cues(p, v, 1, layerBefore, layers[v]);   // after the parts and the aim lock
        loops(p, v, 1, layers[v].playing() ? layers[v].current() : nullptr, v == (first ? 1u : 0u));   // F3
        // U01: the bones a body layer moved get their world transforms now (as the aim lock does), so what runs
        // later in the frame (physics of their children, the hands and the gun) reads the recoil pose. Only the layer's own
        // bones are written; no physics bone or setting is touched.
        if (layers[v].playing() || layerWrites.size() != writesBefore) { RE::NiUpdateData u{};
            for (auto& w : layerWrites) if (w.node && sameTransform(w.node->local, w.written) && st.actor && hazeWeaponVisuals::descends(w.node.get(), st.actor.get())) w.node->Update(u); }
    }
}
// BELT. Per view, its own binding (the weapon root and looks of that view, re-bound
// when they change; NiPointer only). on: the rule applies to the installed looks; k: rounds left. Nodes 1..min(k, N) shown,
// the rest hidden; a node the playing part clip drives is left to the clip. Only differing values are written; leaving the
// rule (no belt / off / another gun) shows what it hid. Main thread, after update().
struct BeltView { RE::NiPointer<RE::NiNode> root; std::string looks; const void* rule = nullptr; bool on = false;
                  std::vector<RE::NiPointer<RE::NiAVObject>> nodes; std::vector<bool> hidden; };
inline std::array<BeltView, 2> beltViews;
inline unsigned beltLogs = 0;
inline void releaseBelt(BeltView& b) {
    for (std::size_t i = 0; i < b.nodes.size(); ++i) if (b.nodes[i] && i < b.hidden.size() && b.hidden[i] && b.nodes[i]->GetAppCulled()) b.nodes[i]->SetAppCulled(false);
    b = {};
}
inline void updateBelt(RE::PlayerCharacter* p, const RE::TESObjectWEAP* w, const hazePack::Belt* belt, bool on, int k, std::string_view look) {
    const auto main = RE::Main::GetSingleton(); if (!main || main->threadID != GetCurrentThreadId()) return;
    for (std::size_t v = 0; v < beltViews.size(); ++v) {
        auto& b = beltViews[v];
        auto root = p && w && belt ? weaponRoot(p, w, v == 1) : nullptr;
        if (!root) { if (b.root || !b.nodes.empty()) releaseBelt(b); continue; }
        auto looks = looksOf(root);
        const std::string sig = looks && looks->name.c_str() ? looks->name.c_str() : "";
        if (root != b.root.get() || sig != b.looks || belt != b.rule || on != b.on) {
            releaseBelt(b);
            b.root.reset(root); b.looks = sig; b.rule = belt; b.on = on;
            std::size_t found = 0;
            for (const auto& name : belt->nodes) {
                const RE::BSFixedString key(name.c_str()); RE::NiAVObject* o = looks ? looks->GetObjectByName(key) : nullptr;
                if (!o) o = hazeWeaponVisuals::findBase(root, key);
                found += o != nullptr;
                b.nodes.emplace_back(o); b.hidden.push_back(false);
            }
            if (beltLogs++ < 32) HAZE_DIAG_INFO("Haze belt: {} {} nodes {}/{} look {} rule {}", w->GetName() ? w->GetName() : "?", v ? "1p" : "3p", found, belt->nodes.size(), look, on ? "on" : "off");
        }
        if (!on) continue;
        auto& st = views[v];
        for (std::size_t i = 0; i < b.nodes.size(); ++i) {
            auto o = b.nodes[i].get(); if (!o) continue;
            if (players[v].playing() && players[v].anyDriven([&](int h) { return h >= 0 && static_cast<std::size_t>(h) < st.nodes.size() && st.nodes[static_cast<std::size_t>(h)].get() == o; }))
                continue;   // B3: the clip owns this node now
            const bool show = static_cast<int>(i) < k;
            if (o->GetAppCulled() == show) o->SetAppCulled(!show);
            b.hidden[i] = !show;
        }
    }
}
// (R): culls the core writes last in the frame (after the part clips and BELT): the
// shown looks' MODANCHOR hide names and, while the magazine is out, a tracks gun's MAGDROP nodes. Per view its own binding
// (re-bound when the root, the looks or the names change); a node it culled is shown again when it stops. Main thread.
struct HideView { RE::NiPointer<RE::NiNode> root; std::string key; std::vector<RE::NiPointer<RE::NiAVObject>> nodes; std::vector<bool> ours; };
inline std::array<HideView, 2> hideViews;
inline bool hazeCulled(const RE::NiAVObject* o) {
    if (!o || !o->GetAppCulled()) return false;
    for (const auto& h : hideViews) for (std::size_t i = 0; i < h.nodes.size() && i < h.ours.size(); ++i) if (h.ours[i] && h.nodes[i].get() == o) return true;
    for (const auto& v : views) if (v.magazineHidden) for (const auto& n : v.magazineNodes) if (n.get() == o) return true;
    return false;
}
inline unsigned hideLogs = 0, dropLogs = 0;
inline std::uint64_t droppedSerial = 0;
inline RE::NiAVObject* named(RE::NiNode* root, const std::string& name, const RE::TESForm* w = nullptr) {
    const RE::BSFixedString key(name.c_str()); RE::NiAVObject* o = nullptr;
    if (auto looks = looksOf(root)) o = looks->GetObjectByName(key);
    if (!o && w) o = standIn(root, w, name);   // the look that stands in for the node (thrown / dropped / hidden)
    if (!o) o = hazeWeaponVisuals::findBase(root, key);
    return o;
}
inline void releaseHides(HideView& h) {
    for (std::size_t i = 0; i < h.nodes.size(); ++i) if (h.nodes[i] && i < h.ours.size() && h.ours[i] && h.nodes[i]->GetAppCulled()) h.nodes[i]->SetAppCulled(false);
    h = {};
}
inline void updateHides(RE::PlayerCharacter* p, const RE::TESObjectWEAP* w, const std::vector<std::string>& names) {
    const auto main = RE::Main::GetSingleton(); if (!main || main->threadID != GetCurrentThreadId()) return;
    for (std::size_t v = 0; v < hideViews.size(); ++v) {
        auto& h = hideViews[v];
        auto root = p && w && !names.empty() ? weaponRoot(p, w, v == 1) : nullptr;
        if (!root) { if (h.root || !h.nodes.empty()) releaseHides(h); continue; }
        auto looks = looksOf(root);
        std::string key = looks && looks->name.c_str() ? looks->name.c_str() : ""; key += '|';
        for (const auto& n : names) { key += n; key += ','; }
        if (root != h.root.get() || key != h.key) {
            releaseHides(h); h.root.reset(root); h.key = key; std::size_t found = 0;
            for (const auto& n : names) if (auto o = named(root, n, w)) { h.nodes.emplace_back(o); h.ours.push_back(false); ++found; }
            if (hideLogs++ < 32) HAZE_DIAG_INFO("Haze hides: {} {} nodes {}/{} ({})", w->GetName() ? w->GetName() : "?", v ? "1p" : "3p", found, names.size(), key);
        }
        for (std::size_t i = 0; i < h.nodes.size(); ++i) if (auto o = h.nodes[i].get(); o && !o->GetAppCulled()) { o->SetAppCulled(true); h.ours[i] = true; }
    }
}
// the out of a tracks magazine - a copy of each shown MAGDROP node falls (once per accepted out).
inline void spawnMagDrop(RE::PlayerCharacter* p, const RE::TESObjectWEAP* w, const std::vector<hazePack::MagDrop>& dropList, bool first,
                         std::uint64_t session, const hazeCasing::Settings& config, const char* why);
inline void dropTracksMagazine(RE::PlayerCharacter* p, const RE::TESObjectWEAP* w, const std::vector<hazePack::MagDrop>* drops, bool first,
                               std::uint64_t serial, bool now, std::uint64_t session, const hazeCasing::Settings& config) {
    const auto main = RE::Main::GetSingleton(); if (!main || main->threadID != GetCurrentThreadId()) return;
    if (!now || !drops || drops->empty() || !p || !w) { droppedSerial = serial; return; }
    if (serial == droppedSerial) return;
    droppedSerial = serial;
    spawnMagDrop(p, w, *drops, first, session, config, "reload out");
}
// SHOTDROP - the part clip `id` of view v (0 third, 1 first person) passed `at` seconds since it
// started (once per start). A clip that already ended is not caught.
inline std::array<std::uint64_t, 2> shotDropSerial{};
inline bool clipPassed(std::size_t v, std::string_view id, float at) {
    if (v > 1 || id.empty()) return false;
    const auto* c = players[v].current(); if (!c || c->id != id) return false;
    const auto serial = startSerial[v][0]; if (shotDropSerial[v] == serial) return false;
    if (players[v].clipTime() < at && players[v].playing()) return false;
    shotDropSerial[v] = serial; return true;
}
// One drop of the shown MAGDROP nodes of the view (a reload out or SHOTDROP).
inline void spawnMagDrop(RE::PlayerCharacter* p, const RE::TESObjectWEAP* w, const std::vector<hazePack::MagDrop>& dropList, bool first,
                         std::uint64_t session, const hazeCasing::Settings& config, const char* why) {
    const auto* drops = &dropList;
    if (const auto main = RE::Main::GetSingleton(); !main || main->threadID != GetCurrentThreadId() || !p || !w || dropList.empty()) return;
    if (!hazeMagazineDrop::display.accepts(config, p)) return;   // option off / too soon / no scene node - no lookup, no clone
    auto root = weaponRoot(p, w, first); if (!root) return;
    std::vector<hazeMagazineDrop::Part> parts; hazeMagazineDrop::Box box; bool boxed = false;
    for (const auto& d : *drops) {
        if (d.thrown) continue;   // MAGTHROW nodes leave when their clip throws them
        auto o = named(root, d.node, w); if (!o || o->GetAppCulled()) continue;
        bool hidden = false; for (auto a = o->parent; a && a != root; a = a->parent) if (a->GetAppCulled()) { hidden = true; break; }
        if (hidden) continue;
        auto copy = o->Clone(); RE::NiPointer<RE::NiAVObject> c(copy ? netimmerse_cast<RE::NiAVObject*>(copy) : nullptr); if (!c) continue;
        parts.push_back({std::move(c), o->world});
        if (!boxed) {
            const auto& t = o->world; boxed = true;
            const hazeMagazineDrop::V3 cl{d.box[0], d.box[1], d.box[2]}, ll{d.box[3], d.box[4], d.box[5]}, tl{d.box[6], d.box[7], d.box[8]};
            box.center = hazeMagazineDrop::apply(t.rotate, cl * t.scale) + hazeMagazineDrop::point(t.translate);
            box.longAxis = hazeMagazineDrop::unit(hazeMagazineDrop::apply(t.rotate, ll)); box.thinAxis = hazeMagazineDrop::unit(hazeMagazineDrop::apply(t.rotate, tl));
            box.halfLong = d.box[9] * t.scale; box.halfMid = d.box[10] * t.scale; box.halfThin = d.box[11] * t.scale;
        }
    }
    const bool shown = !parts.empty() && hazeMagazineDrop::display.spawn(p, std::move(parts), box, session, config);
    if (dropLogs++ < 16) HAZE_DIAG_INFO("Haze tracks magazine drop: {} {} dropped={} ({})", w->GetName() ? w->GetName() : "?", first ? "1p" : "3p", shown, why);
}
// MAGTHROW - per shown view and thrown node, its pose at the clip start and its last two shown
// frames; the shown -> culled step of a playing part clip (after a move > 5 in the gun frame) launches the MAGDROP copy.
struct ThrowTrack { std::uint64_t serial = 0; const RE::NiAVObject* node = nullptr; bool bound = false, visible = false, thrown = false, hasPrev = false;
                    RE::NiPoint3 startGun{}; RE::NiTransform last{}, prev{}; float lastDt = 0; };
inline std::array<std::array<ThrowTrack, 8>, 2> throwTracks{};
inline unsigned throwLogs = 0;
// S4: false = the drop display refused it for now (option off / its 150 ms gap) - tried again next frame.
inline bool spawnThrow(RE::PlayerCharacter* p, const RE::TESObjectWEAP* w, const hazePack::MagDrop& d, RE::NiAVObject* o, const ThrowTrack& t, bool first,
                       std::uint64_t session, const hazeCasing::Settings& config, float moved, const RE::NiNode* gunRoot) {
    if (!hazeMagazineDrop::display.accepts(config, p)) return false;
    auto copy = o->Clone(); RE::NiPointer<RE::NiAVObject> c(copy ? netimmerse_cast<RE::NiAVObject*>(copy) : nullptr); if (!c) return true;
    // a start behind a wall / under the floor seen from the gun root moves to the ray hit (2 back)
    RE::NiTransform m = t.last; bool moved2 = false; float hitAt = -1.f;
    if (gunRoot) if (auto cell = p->GetParentCell()) if (auto physics = cell->GetbhkWorld()) {
        RE::BSReadLockGuard guard(physics->worldLock);
        if (auto world = physics->GetWorld1()) {
            const RE::NiPoint3 from = gunRoot->world.translate, to = m.translate; RE::hkpWorldRayCastOutput hit{};
            if ((to - from).Length() > 1.f) { hazeAim::cast(*world, *p, from, to, hit);
                if (hit.HasHit() && std::isfinite(hit.hitFraction) && hit.hitFraction >= 0.f && hit.hitFraction < 1.f) {
                    hitAt = hit.hitFraction; auto dir = to - from; const float len = dir.Length(); dir *= 1.f / len;
                    m.translate = from + dir * std::max(0.f, len * hit.hitFraction - 2.f); moved2 = true; } }
        }
    }
    std::vector<hazeMagazineDrop::Part> parts; parts.push_back({std::move(c), m});
    hazeMagazineDrop::Box box;
    const hazeMagazineDrop::V3 cl{d.box[0], d.box[1], d.box[2]}, ll{d.box[3], d.box[4], d.box[5]}, tl{d.box[6], d.box[7], d.box[8]};
    box.center = hazeMagazineDrop::apply(m.rotate, cl * m.scale) + hazeMagazineDrop::point(m.translate);
    box.longAxis = hazeMagazineDrop::unit(hazeMagazineDrop::apply(m.rotate, ll)); box.thinAxis = hazeMagazineDrop::unit(hazeMagazineDrop::apply(m.rotate, tl));
    box.halfLong = d.box[9] * m.scale; box.halfMid = d.box[10] * m.scale; box.halfThin = d.box[11] * m.scale;
    hazeMagazineDrop::Launch l{};
    if (t.hasPrev && t.lastDt > 0) {
        auto v = (t.last.translate - t.prev.translate) * (1.f / t.lastDt); const float speed = v.Length(); if (speed > 3000.f) v *= 3000.f / speed;
        l.velocity = hazeMagazineDrop::point(v);
        const auto R = t.last.rotate * t.prev.rotate.Transpose();   // world turn between the two frames
        const float tr = std::clamp((R.entry[0][0] + R.entry[1][1] + R.entry[2][2] - 1.f) * .5f, -1.f, 1.f), angle = std::acos(tr);
        const hazeMagazineDrop::V3 axis{R.entry[2][1] - R.entry[1][2], R.entry[0][2] - R.entry[2][0], R.entry[1][0] - R.entry[0][1]};
        if (angle > 1e-4f && hazeMagazineDrop::length(axis) > 1e-6f) { l.spinAxis = hazeMagazineDrop::unit(axis); l.spinRate = std::min(angle / t.lastDt, 40.f); }
    }
    bool fixedV = false;   // MAGTHROWV of the clip playing in this view
    if (const auto* c = players[first ? 1 : 0].current()) for (const auto& tv : d.velocities) if (tv.clip == c->id) {
        const RE::NiPoint3 g{tv.v[0], tv.v[1], tv.v[2]}; const RE::NiPoint3 wv = gunRoot ? gunRoot->world.rotate * g : g;
        l.velocity = hazeMagazineDrop::point(wv); l.spinRate = tv.spin; fixedV = true; break; }
    const bool shown = hazeMagazineDrop::display.spawn(p, std::move(parts), box, session, config, &l);
    if (fixedV && throwLogs < 16) HAZE_DIAG_INFO("Haze magazine throw: MAGTHROWV velocity of the playing clip");
    if (throwLogs++ < 16) HAZE_DIAG_INFO("Haze magazine throw: {} {} {} moved {:.1f} speed {:.0f} spin {:.1f} start z {:.1f} over the player, {:.0f} from the gun{} shown={}",
        w->GetName() ? w->GetName() : "?", first ? "1p" : "3p", d.node, moved, hazeMagazineDrop::length(l.velocity), l.spinRate, m.translate.z - p->GetPosition().z,
        gunRoot ? (m.translate - gunRoot->world.translate).Length() : 0.f, moved2 ? fmt::format(" (wall / floor hit at {:.2f} of the way - started there)", hitAt) : std::string{}, shown);
    return true;
}
// view: the shown view (1 first, 0 third, -1 none); dt = game seconds (0 paused: nothing is read).
inline void throws(RE::PlayerCharacter* p, const RE::TESObjectWEAP* w, const std::vector<hazePack::MagDrop>& drops, int view, float dt,
                   std::uint64_t session, const hazeCasing::Settings& config) {
    if (const auto main = RE::Main::GetSingleton(); !main || main->threadID != GetCurrentThreadId() || !p || !w) return;
    if (!(dt > 0)) return;
    for (std::size_t v = 0; v < 2; ++v) {
        auto& tracks = throwTracks[v];
        auto root = static_cast<int>(v) == view ? weaponRoot(p, w, v == 1) : nullptr;
        if (!root || !players[v].playing()) { tracks = {}; continue; }
        const auto serial = startSerial[v][0];
        for (std::size_t i = 0; i < drops.size() && i < tracks.size(); ++i) {
            auto& t = tracks[i]; if (!drops[i].thrown) { t = {}; continue; }
            auto o = named(root, drops[i].node, w); if (!o) { t = {}; continue; }
            const bool vis = !o->GetAppCulled();
            if (!t.bound || t.serial != serial || t.node != o) {   // a new clip start: its start pose
                t = {}; t.bound = true; t.serial = serial; t.node = o; t.visible = vis; t.startGun = (root->world.Invert() * o->world).translate; t.last = o->world; continue; }
            if (vis) { t.prev = t.last; t.last = o->world; t.lastDt = dt; t.hasPrev = true; t.visible = true; continue; }
            if (t.visible && !t.thrown) {
                const float moved = ((root->world.Invert() * t.last).translate - t.startGun).Length();
                if (moved > 5.f) { if (!spawnThrow(p, w, drops[i], o, t, v == 1, session, config, moved, root)) continue;   // S4: stays visible = retried
                    t.thrown = true; }
            }
            t.visible = false;
        }
    }
}
// A graph event of the player (main thread). Starts the named clip / the data's triggers in the current view.
inline void event(std::string_view tag, std::string_view payload) {
    if (hazePartMotion::lower(tag).starts_with(shotEvent)) return;   // only shot() starts the shot triggers
    auto camera = RE::PlayerCamera::GetSingleton(); const std::size_t v = camera && camera->IsInFirstPerson() ? 1 : 0;
    if (!gun || !views[v].root) {   // replayed by update
        if (hazeDiagOn() && eventLogs++ < 24) SKSE::log::info("Part motion event {} {}: pending (gun {} / view {} not bound yet)", v ? "1p" : "3p", tag, gun ? gun->id.c_str() : "-", views[v].root ? "bound" : "unbound");
        pendingTag = tag; pendingPayload = payload; pendingAge = 0; pendingStamp = hazeModRuntime::stamp(); pendingGeneration = actionGeneration.load(std::memory_order_acquire); return; }
    const auto view = v ? hazePartMotion::View::first : hazePartMotion::View::third;
    bool any = false, started = false;
    if (auto id = hazePartMotion::clipFromEvent(tag, payload)) { any = true; started |= startClip(v, view, *id); }
    for (const auto* c : gun->triggered(tag, view)) { any = true; started |= startClip(v, view, c->id); }
    if (hazeDiagOn() && eventLogs++ < 24) SKSE::log::info("Part motion event {} {} gun {}: clip {} started={}", v ? "1p" : "3p", tag, gun->id, any ? "found" : "none in the data", started);
}
// does the held gun's data start a clip on a shot in this view (third = false / first = true)?
inline bool shotClips(const RE::TESForm* weapon, bool first) {
    if (!gun || weapon != gunWeapon) return false;
    const auto view = first ? hazePartMotion::View::first : hazePartMotion::View::third;
    for (const auto& t : gun->triggers) if (t.view == view && t.event.starts_with(shotEvent)) return true;
    return false;
}
// One confirmed cartridge of the held gun (main thread, core finishChecked). parts = part clips started,
// body = body layer clips started (each drives at least one bone), wanted = shot clips the data names for this view.
struct ShotResult { unsigned parts = 0, body = 0, wanted = 0, last = 0; };
// last = this cartridge emptied the gun (a BOLTHOLD gun starts the BOLTLAST clip of each triggered shot clip).
inline ShotResult shot(const RE::TESForm* weapon, bool ads, bool last = false) {
    ShotResult r;
    if (!gun || weapon != gunWeapon) return r;
    auto camera = RE::PlayerCamera::GetSingleton(); const std::size_t v = camera && camera->IsInFirstPerson() ? 1 : 0;
    const auto view = v ? hazePartMotion::View::first : hazePartMotion::View::third;
    if (!shotClips(weapon, v == 1)) return r;
    if (!views[v].root) { if (shotLogs++ < 16) SKSE::log::warn("Part motion shot: no {} weapon model yet - no shot clip", v ? "1p" : "3p"); return r; }
    for (const std::string_view tag : {shotEvent, ads ? shotEventAds : shotEventHip})
        for (const auto* c : gun->triggered(tag, view)) {
            ++r.wanted; std::size_t k = 0; bool ok = false;
            if (last && cuePack && cuePack->boltHold) for (const auto& bl : cuePack->boltLast) if (bl.first == (v == 1) && bl.shot == c->id) {
                Binder b{&views[v]};
                ok = startClip(v, view, bl.last, &k) && !(k == 0 && movesBody(v, b));
                if (ok) ++r.last;
                else if (boltLogs++ < 16) SKSE::log::warn("Bolt hold: last-round clip {} {} not started - shot clip {} instead", v ? "1p" : "3p", bl.last, c->id);
                break;
            }
            if (!ok) ok = startClip(v, view, c->id, &k);
            if (ok) ++(k ? r.body : r.parts);
        }
    if (shotLogs++ < 16 || (r.last && boltLogs++ < 16)) HAZE_DIAG_INFO("Part motion shot: {} ads={} last={} wanted={} parts={} body={} lastClips={} (part nodes {}, body bones {})", v ? "1p" : "3p", ads,
        last, r.wanted, r.parts, r.body, r.last, players[v].drivenCount(), layers[v].drivenCount());
    return r;
}
// Cheap pre-filter for the graph event sink (any thread): could this tag concern part motion at all?
inline bool interesting(std::string_view tag) {   // reads only the library (frozen after data load); the sink lowers the tag
    if (tag.starts_with(shotEvent)) return false;   // never from the graph
    if (tag.starts_with(hazePartMotion::eventName)) return true;
    // P2: sorted trigger list instead of every gun x trigger
    const auto it = std::lower_bound(triggerEvents.begin(), triggerEvents.end(), tag, [](const std::string& a, std::string_view b) { return std::string_view(a) < b; });
    return it != triggerEvents.end() && std::string_view(*it) == tag;
}
}
