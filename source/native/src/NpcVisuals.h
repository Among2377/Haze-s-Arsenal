#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
// NPC gun visuals, MCM [NpcGun], each default off.
//  bCasings     cases leave an NPC's Haze gun when it shoots (bolt / pump: when it works the action; revolver / break
//               action: at its reload) - hazeCasing::npcDisplay, the player's casing count and lifetime
//  bMagazines   a reloading NPC drops a copy of its magazine (hazeMagazineVisual::npcDrop -> hazeMagazineDrop::npcDisplay)
//               and its gun shows no magazine until the new one is seated (magazine-haze / core guns: the magazine
//               pieces; tracks guns: the MAGDROP nodes, which also drop for NPCs now)
//  bPartMotion  the gun's part clips (bolt, lever, hammer ...) play on the NPC's third-person gun: the graph annotations of
//               its reload / cycle clips (HazePartMotion.<clip> or a data trigger, the NPC sets copy the player's clips) and
//               its shots (the data's "hazeshot" / "hazeshot.hip" triggers). Weapon-model nodes only: no body layer, no
//               look clone, no sound cue, no bolt hold; a magazine-haze gun's magazine shapes are never driven.
// Visual only: no inventory, ammunition, AI, graph variable or save change. Everything runs on the main thread except the
// graph sink, which only queues (bounded). Off = no sink, slot or request; turning an option off clears what it showed.
// Nothing beyond `range` from the player; at most maxSlots NPC guns move parts at once.
#include "NpcGunBridge.h"
#include "CasingVisual.h"
#include "MagazineVisual.h"
#include "PartMotionBridge.h"
#include <algorithm>
#include <atomic>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace hazeNpcVisual {
inline std::atomic_bool casings{false}, magazines{false}, parts{false};
inline constexpr float range = 4096.f;            // game units from the player
inline constexpr std::size_t maxSlots = 24, maxQueued = 64;

inline void settings(bool c, bool m, bool p) {
    if (c != casings.load() || m != magazines.load() || p != parts.load())
        SKSE::log::info("Haze NPC visuals: casings={} magazines={} part motion={} (MCM [NpcGun]; visual only)", c, m, p);
    casings = c; magazines = m; parts = p;
}
inline bool inReach(const RE::Actor* a, const RE::PlayerCharacter* p, float scale = 1.f) {
    return a && p && a->GetPosition().GetDistance(p->GetPosition()) <= range * scale;
}

// ------------------------------------------------------------------------------------------- casings and magazines
struct Request {
    RE::FormID actor = 0; const RE::TESObjectWEAP* weapon = nullptr; float delay = 0;
    hazeCasing::Kind kind = hazeCasing::Kind::rifle; std::uint8_t count = 1; bool magazine = false, unloading = false;
    float seat = 0;   // seconds after the drop until the new magazine is in (the magazine is shown again)
};
inline std::vector<Request> requests;   // main thread
// NPC guns with the magazine out. Main thread. Re-culled every frame (after the part clips); shown again on time or as
// soon as anything about the reload / gun / actor / option changes.
inline RE::NiNode* rootOf(RE::Actor* a, const RE::TESObjectWEAP* w);   // below (part motion)
struct Hidden { const RE::TESObjectWEAP* weapon = nullptr; hazeMagazineVisual::NpcHidden pieces; float left = 0; bool done = false; };
inline std::unordered_map<RE::FormID, Hidden> hidden;
inline unsigned hideLogs = 0;
inline void showAll() { for (auto& [id, h] : hidden) h.pieces.restore(); hidden.clear(); }
// A tracks gun (its part clips own the magazine): copies of its shown MAGDROP nodes fall and those nodes are culled.
inline bool tracksDrop(RE::PlayerCharacter* p, RE::Actor* a, const RE::TESObjectWEAP* w, const hazeCasing::Settings& config,
                       hazeMagazineVisual::NpcHidden& hide) {
    const auto* pg = hazeRegistry::packModel(w); if (!pg || pg->magDrops.empty()) return false;
    auto root = rootOf(a, w); if (!root) return false;
    std::vector<hazeMagazineDrop::Part> parts; hazeMagazineDrop::Box box; bool boxed = false;
    hide.model.reset(root);
    for (const auto& d : pg->magDrops) {
        auto o = hazePartMotionBridge::named(root, d.node, w); if (!o || o->GetAppCulled()) continue;
        bool culled = false; for (auto up = o->parent; up && up != root; up = up->parent) if (up->GetAppCulled()) { culled = true; break; }
        if (culled) continue;
        hide.originals.emplace_back(o);
        if (d.thrown) continue;   // a MAGTHROW node is hidden, never dropped as a copy (NPCs throw nothing)
        auto copy = o->Clone(); RE::NiPointer<RE::NiAVObject> c(copy ? netimmerse_cast<RE::NiAVObject*>(copy) : nullptr); if (!c) continue;
        hazeWeaponVisuals::stripCollision(c.get()); c->name = "Haze_DroppedMagazine"; c->SetAppCulled(false);
        parts.push_back({std::move(c), o->world});
        if (!boxed) {
            const auto& t = o->world; boxed = true;
            const hazeMagazineDrop::V3 cl{d.box[0], d.box[1], d.box[2]}, ll{d.box[3], d.box[4], d.box[5]}, tl{d.box[6], d.box[7], d.box[8]};
            box.center = hazeMagazineDrop::apply(t.rotate, cl * t.scale) + hazeMagazineDrop::point(t.translate);
            box.longAxis = hazeMagazineDrop::unit(hazeMagazineDrop::apply(t.rotate, ll)); box.thinAxis = hazeMagazineDrop::unit(hazeMagazineDrop::apply(t.rotate, tl));
            box.halfLong = d.box[9] * t.scale; box.halfMid = d.box[10] * t.scale; box.halfThin = d.box[11] * t.scale;
        }
    }
    if (!hide.active()) { hide.model.reset(); return false; }
    hide.reapply();
    if (!parts.empty()) hazeMagazineDrop::npcDisplay.spawn(p, std::move(parts), box, 1, config, nullptr, a);
    return true;
}
inline void hideFor(RE::PlayerCharacter* p, RE::Actor* a, const RE::TESObjectWEAP* w, const hazeCasing::Settings& config, float seat) {
    const auto id = a->GetFormID();
    if (auto old = hidden.find(id); old != hidden.end()) { old->second.pieces.restore(); hidden.erase(old); }
    Hidden h; h.weapon = w; h.left = std::max(.2f, seat);
    const auto* g = hazePartMotionBridge::resolveUncached(w);
    const bool tracks = g && g->magazine == hazePartMotion::Magazine::tracks;
    if (tracks) tracksDrop(p, a, w, config, h.pieces);
    else hazeMagazineVisual::npcDrop(p, a, w, config, &h.pieces);   // the drop may be refused (gap / count); the hide is recorded either way
    const bool ok = h.pieces.active();
    if (hideLogs < 16) { ++hideLogs; HAZE_DIAG_INFO("Haze NPC magazine out: actor={:08X} gun={:08X} {} pieces={} hidden={} for {:.2f} s", id, w->GetFormID(), tracks ? "tracks" : "haze", h.pieces.originals.size(), ok, h.left); }
    if (ok) hidden.emplace(id, std::move(h));
}

// ---------------------------------------------------------------------------------------------------- part motion
struct Slot {
    RE::FormID actor = 0; const RE::TESObjectWEAP* weapon = nullptr; const hazePartMotion::Gun* gun = nullptr;
    RE::NiPointer<RE::NiNode> root; std::vector<RE::NiPointer<RE::NiAVObject>> nodes; std::vector<RE::BSFixedString> skip;
    hazePartMotion::Player player; float idle = 0;
};
struct Binder {
    Slot* s;
    std::optional<int> find(std::string_view name) {
        if (!s->root) return std::nullopt;
        const RE::BSFixedString key(std::string(name).c_str());
        auto o = hazeWeaponVisuals::findBase(s->root.get(), key); if (!o) return std::nullopt;
        for (const auto& k : s->skip) if (hazeWeaponVisuals::findBase(o, k)) return std::nullopt;   // magazine haze: left alone
        s->nodes.emplace_back(o); return static_cast<int>(s->nodes.size() - 1);
    }
    hazePartMotion::Pose rest(int h) {
        const auto* o = s->nodes[static_cast<std::size_t>(h)].get(); auto r = hazePartMotionBridge::poseOf(o);
        if (!r.visible && hazePartMotionBridge::hazeCulled(o)) r.visible = true;
        return r;
    }
    void set(int h, const hazePartMotion::Pose& p) {
        auto o = s->nodes[static_cast<std::size_t>(h)].get(); if (!o) return;
        o->local.translate = {p.t[0], p.t[1], p.t[2]};
        o->local.rotate = hazeMagazineDrop::matrix(hazeMagazineDrop::Quat{p.q[0], p.q[1], p.q[2], p.q[3]});
        o->local.scale = p.s;
        if (p.hasVisible && o->GetAppCulled() == p.visible) o->SetAppCulled(!p.visible);
    }
};
inline std::vector<Slot> slots;   // main thread; reserved once, so a Slot never moves while a Binder points at it
inline std::unordered_map<const RE::TESObjectWEAP*, const hazePartMotion::Gun*> guns;
inline std::size_t gunsFor = static_cast<std::size_t>(-1);
inline unsigned logs = 0;
inline const hazePartMotion::Gun* gunOf(const RE::TESObjectWEAP* w) {
    if (!w || hazePartMotionBridge::library.guns.empty()) return nullptr;
    if (gunsFor != hazePartMotionBridge::library.guns.size()) { guns.clear(); gunsFor = hazePartMotionBridge::library.guns.size(); }
    if (auto i = guns.find(w); i != guns.end()) return i->second;
    const auto* g = hazePartMotionBridge::resolveUncached(w); guns.emplace(w, g); return g;   // not the player's one-entry cache
}
inline RE::NiNode* rootOf(RE::Actor* a, const RE::TESObjectWEAP* w) {
    auto scene = a ? a->Get3D(false) : nullptr; if (!scene || !w) return nullptr;
    const auto& biped = a->GetBiped(false); if (!biped) return nullptr;
    for (auto i = static_cast<int>(RE::BIPED_OBJECTS::kHandToHandMelee); i < static_cast<int>(RE::BIPED_OBJECTS::kTotal); ++i) {
        const auto& o = biped->objects[i];
        if (o.item == w && o.partClone) if (auto n = o.partClone->AsNode(); n && hazeWeaponVisuals::descends(n, scene)) return n;
    }
    return nullptr;
}
inline void release(Slot& s) {   // the nodes it moved go back to rest (the slot holds references, so this never writes freed memory)
    if (s.root) { Binder b{&s}; s.player.interrupt(b); }
    s.nodes.clear(); s.root.reset(); s.gun = nullptr; s.weapon = nullptr;
}
inline void bindSlot(Slot& s, RE::FormID actor, const RE::TESObjectWEAP* w, const hazePartMotion::Gun* g, RE::NiNode* root) {
    s.actor = actor; s.weapon = w; s.gun = g; s.root.reset(root); s.nodes.clear(); s.skip.clear(); s.idle = 0;
    if (g->magazine == hazePartMotion::Magazine::haze) if (const auto* pg = hazeRegistry::packModel(w); pg && pg->magazine)
        for (const auto& pc : pg->magazine->pieces) s.skip.emplace_back(pc.shape.c_str());
    Binder b{&s}; s.player.bind(g, b);
}
inline Slot* slotFor(RE::Actor* a, const RE::TESObjectWEAP* w) {
    const auto* g = gunOf(w); if (!g) return nullptr;
    auto root = rootOf(a, w); if (!root) return nullptr;
    const auto id = a->GetFormID();
    for (auto& s : slots) if (s.actor == id) {
        if (s.weapon != w || s.gun != g || s.root.get() != root) { release(s); bindSlot(s, id, w, g, root); }
        return &s;
    }
    if (slots.capacity() < maxSlots) slots.reserve(maxSlots);
    if (slots.size() >= maxSlots) {   // the slot idle longest gives way; none while every slot plays
        auto it = std::max_element(slots.begin(), slots.end(), [](const Slot& x, const Slot& y) { return x.idle < y.idle; });
        if (it->player.playing()) return nullptr;
        release(*it); slots.erase(it);
    }
    slots.emplace_back(); auto& s = slots.back(); bindSlot(s, id, w, g, root);
    if (logs++ < 8) HAZE_DIAG_INFO("Haze NPC part motion: actor={:08X} gun {} ({} slot(s))", id, g->id, slots.size());
    return &s;
}
inline bool start(Slot& s, std::string_view tag, std::string_view payload) {
    if (!s.gun) return false;
    Binder b{&s}; bool any = false;
    if (auto id = hazePartMotion::clipFromEvent(tag, payload)) any |= s.player.start(hazePartMotion::View::third, *id, 1.f, b);
    for (const auto* c : s.gun->triggered(tag, hazePartMotion::View::third)) any |= s.player.start(hazePartMotion::View::third, c->id, 1.f, b);
    if (any) s.idle = 0;
    return any;
}

// Graph annotations of the NPCs that fire Haze guns. Any thread: lower-case, cheap library filter, bounded queue.
struct Event { RE::FormID actor = 0; std::string tag, payload; };
inline std::mutex eventMutex;
inline std::vector<Event> events;
struct Sink final : RE::BSTEventSink<RE::BSAnimationGraphEvent> {
    RE::BSEventNotifyControl ProcessEvent(const RE::BSAnimationGraphEvent* e, RE::BSTEventSource<RE::BSAnimationGraphEvent>*) override {
        if (!e || !e->holder || !parts.load(std::memory_order_relaxed)) return RE::BSEventNotifyControl::kContinue;
        auto tag = hazePartMotion::lower(e->tag.c_str() ? e->tag.c_str() : "");
        if (!hazePartMotionBridge::interesting(tag)) return RE::BSEventNotifyControl::kContinue;
        std::scoped_lock guard(eventMutex);
        if (events.size() < maxQueued) events.push_back({e->holder->GetFormID(), std::move(tag), e->payload.c_str() ? e->payload.c_str() : ""});
        return RE::BSEventNotifyControl::kContinue;
    }
};
inline Sink sink;
inline std::unordered_set<RE::FormID> bound;   // main thread
inline void bind(RE::Actor* a) {   // again on every shot / reload: a rebuilt 3D has new graphs without the sink
    if (!a || !a->Is3DLoaded()) return;
    a->RemoveAnimationGraphEventSink(&sink);
    if (a->AddAnimationGraphEventSink(&sink)) bound.insert(a->GetFormID());
}
inline void unbind(RE::FormID id) {
    if (!bound.erase(id)) return;
    if (auto a = RE::TESForm::LookupByID<RE::Actor>(id); a && a->Is3DLoaded()) a->RemoveAnimationGraphEventSink(&sink);
}
inline void stopParts() {
    for (auto& s : slots) release(s);
    slots.clear();
    for (auto id : std::vector<RE::FormID>(bound.begin(), bound.end())) unbind(id);
    std::scoped_lock guard(eventMutex); events.clear();
}

// --------------------------------------------------------------------------------------------- the NPC gun AI hook
// Main thread (hazeNpc::visualEvent): kind 0 = a released shot, 1 = an accepted reload (fired = rounds missing).
inline void onEvent(RE::Actor* a, const RE::TESObjectWEAP* w, const hazeNpc::Spec& spec, int kind, int fired) {
    const bool c = casings.load(std::memory_order_relaxed), m = magazines.load(std::memory_order_relaxed), pm = parts.load(std::memory_order_relaxed);
    if ((!c && !m && !pm) || !a || !w) return;
    if (kind == 2) { if (auto h = hidden.find(a->GetFormID()); h != hidden.end()) h->second.done = true; return; }   // reload complete
    auto p = RE::PlayerCharacter::GetSingleton(); if (!inReach(a, p)) return;
    const auto id = a->GetFormID();
    if (pm) {
        if (kind == 1 || !bound.contains(id)) bind(a);   // a reload re-arms it (a rebuilt 3D has new graphs)
        if (kind == 0) if (auto s = slotFor(a, w))
            for (const std::string_view tag : {hazePartMotionBridge::shotEvent, hazePartMotionBridge::shotEventHip}) start(*s, tag, {});
    }
    if (c && spec.ammoClass < 99 && requests.size() < maxQueued) {
        const auto k = hazeCasing::model(spec.ammoClass);
        if (kind == 0 && !spec.unloadAtReload) requests.push_back({id, w, spec.cycle > 0 ? spec.cycle * .45f : 0.f, k, 1, false, false});
        else if (kind == 1 && spec.unloadAtReload && fired > 0) requests.push_back({id, w, .35f, k, static_cast<std::uint8_t>(std::min(fired, 8)), false, true});
    }
    if (m && kind == 1 && !spec.unloadAtReload && requests.size() < maxQueued) {
        // the clip NpcGunBridge picks (the Tactical clip when rounds remain and the gun has one); the new magazine is in at 3/4
        const float clip = fired < spec.capacity && spec.tacticalClip > 0 ? spec.tacticalClip : spec.reload, delay = std::clamp(spec.reload * .2f, .15f, .8f);
        Request r{id, w, delay, hazeCasing::Kind::rifle, 1, true, false}; r.seat = clip * .75f - delay; requests.push_back(r);
    }
}

// ------------------------------------------------------------------------------------------------------ per frame
// Main thread, after the player's visuals. dt = game seconds (0 while paused).
inline void update(RE::PlayerCharacter* p, float dt, bool paused) {
    const bool c = casings.load(std::memory_order_relaxed), m = magazines.load(std::memory_order_relaxed), pm = parts.load(std::memory_order_relaxed);
    // part motion
    if (!pm) { if (!slots.empty() || !bound.empty()) stopParts(); }
    else {
        std::vector<Event> now;
        { std::scoped_lock guard(eventMutex); now.swap(events); }
        for (const auto& e : now) {
            auto a = RE::TESForm::LookupByID<RE::Actor>(e.actor);
            if (!a || a->IsPlayerRef() || !a->Is3DLoaded() || a->IsDead() || !inReach(a, p)) continue;
            auto item = a->GetEquippedObject(false); auto w = item ? item->As<RE::TESObjectWEAP>() : nullptr;
            if (auto s = w ? slotFor(a, w) : nullptr) start(*s, e.tag, e.payload);
        }
        for (std::size_t i = 0; i < slots.size();) {
            auto& s = slots[i];
            auto a = RE::TESForm::LookupByID<RE::Actor>(s.actor);
            auto item = a ? a->GetEquippedObject(false) : nullptr;
            const bool valid = a && a->Is3DLoaded() && !a->IsDead() && a->IsWeaponDrawn() && inReach(a, p, 1.25f) &&
                               item == s.weapon && rootOf(a, s.weapon) == s.root.get();
            if (!valid || s.idle > 10.f) {
                if (!valid && a && (!a->Is3DLoaded() || a->IsDead())) unbind(s.actor);
                release(s); slots.erase(slots.begin() + static_cast<std::ptrdiff_t>(i)); continue;
            }
            Binder b{&s}; s.player.update(dt, b);
            if (!s.player.playing()) s.idle += dt;
            ++i;
        }
        static float sweep = 0; sweep += dt;
        if (sweep > 2.f) {   // sinks of NPCs that unloaded / died / left
            sweep = 0;
            std::vector<RE::FormID> gone;
            for (auto id : bound) { auto a = RE::TESForm::LookupByID<RE::Actor>(id); if (!a || !a->Is3DLoaded() || a->IsDead() || !inReach(a, p, 1.5f)) gone.push_back(id); }
            for (auto id : gone) unbind(id);
        }
    }
    // magazines out - shown again on time or when anything changed; culled again after the part clips otherwise
    if (!m) { if (!hidden.empty()) showAll(); }
    else for (auto it = hidden.begin(); it != hidden.end();) {
        auto& h = it->second; auto a = RE::TESForm::LookupByID<RE::Actor>(it->first);
        auto item = a ? a->GetEquippedObject(false) : nullptr; const auto state = a ? a->AsActorState() : nullptr;
        h.left -= dt;
        const bool keep = !h.done && h.left > 0 && a && a->Is3DLoaded() && !a->IsDead() && a->IsWeaponDrawn() && inReach(a, p, 1.25f) &&
                          item == h.weapon && rootOf(a, h.weapon) == h.pieces.model.get() && !a->IsStaggering() && !a->IsInKillMove() &&
                          (!state || state->GetKnockState() == RE::KNOCK_STATE_ENUM::kNormal);
        if (!keep) { h.pieces.restore(); it = hidden.erase(it); continue; }
        h.pieces.reapply(); ++it;
    }
    // due casing / magazine requests
    std::array<hazeCasing::Request, hazeCasing::queueLimit> batch{}; unsigned n = 0;
    const hazeCasing::Owner owner{1, 0, 0};
    for (std::size_t i = 0; !paused && i < requests.size();) {   // paused: every request waits
        auto& r = requests[i];
        r.delay -= dt;
        if (r.delay > 0 && (r.magazine ? m : c)) { ++i; continue; }   // an option turned off drops its requests
        auto a = RE::TESForm::LookupByID<RE::Actor>(r.actor);
        if (a && inReach(a, p)) {
            if (r.magazine) { if (m) { auto config = hazeCasing::settings; config.magazines = true; hideFor(p, a, r.weapon, config, r.seat); } }
            else if (c) for (unsigned k = 0; k < r.count && n < hazeCasing::queueLimit; ++k) batch[n++] = {owner, r.kind, false, r.unloading, r.actor};
        }
        requests.erase(requests.begin() + static_cast<std::ptrdiff_t>(i));
    }
    if (c || hazeCasing::npcDisplay.active()) {
        auto config = hazeCasing::settings; config.enabled = c;
        hazeCasing::npcDisplay.update(p, dt, p != nullptr, paused, owner, config, batch, n, false);
    }
    if (m || hazeMagazineDrop::npcDisplay.active()) {
        auto config = hazeCasing::settings; config.magazines = m;
        hazeMagazineDrop::npcDisplay.update(p, dt, p != nullptr, paused, 1, config);
    }
}
// Main thread: a new game / load / main menu.
inline void reset() {
    stopParts(); requests.clear(); showAll();
    hazeCasing::npcDisplay.retire(1); hazeMagazineDrop::npcDisplay.retire(1);
}
}
