#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include <atomic>
// (analysis
// the favourited, unequipped pack gun that the
// pack's IED preset draws on the back (HazeBackRight) gets the same FO4 looks and finishes as when it is equipped.
//  - target: IED's object beside / under the node HazeBackRight in the player's 3rd-person 3D whose model contains every
//    hide name of a pack gun's MODSLOT positions (data-driven: any pack, any gun; Haze displays never match).
//  - looks: the instance of that form equipped most recently (still in the inventory), else the first marked instance in
//    the inventory, else the base model.
//  - the same hazeWeaponVisuals::applyLooks / applyFinishes as the equipped gun; IED rebuilds its 3D on equip, load and
//    cell changes, so the target is looked up again every pass (4 Hz) and work is done only when the target or looks change.
// This is the one place the plugin adds children to an IED object (IEDVisuals.h keeps its "no IED scene traversal" rule
// for Haze guns); IED's own object transform / visibility are never touched.
#include "WeaponVisuals.h"
#include <chrono>
#include <fstream>
#include <unordered_map>
namespace hazeFavoriteLooks {
inline constexpr const char* anchor = "HazeBackRight";
// the IED holster nodes whose objects are
// dressed - long guns on the back, sidearms on the right / left hip; FavoriteLooks.ini "Anchor=<node>" lines add more.
inline std::vector<std::string> anchors{anchor, "HazePrimaryBackReference", "HazeBackLeft", "HazePistolRightHip", "WeaponSword"};
inline void readAnchors() {
    anchors = {anchor, "HazePrimaryBackReference", "HazeBackLeft", "HazePistolRightHip", "WeaponSword"};
    std::ifstream in("Data/SKSE/Plugins/HazeArsenal/FavoriteLooks.ini"); std::string line;
    while (std::getline(in, line)) {
        const auto start = line.find_first_not_of(" \t"); if (start == std::string::npos || line[start] == ';' || line[start] == '#') continue;
        const auto eq = line.find('=', start); if (eq == std::string::npos) continue;
        auto key = line.substr(start, eq - start); key.erase(key.find_last_not_of(" \t") + 1);
        auto value = line.substr(eq + 1); value.erase(0, value.find_first_not_of(" \t")); value.erase(value.find_last_not_of(" \t\r") + 1);
        if (key == "Anchor" && !value.empty() && value.size() < 64 && std::find(anchors.begin(), anchors.end(), value) == anchors.end()) anchors.push_back(value);
    }
}
struct Gun { RE::TESObjectWEAP* form = nullptr; const hazePack::ModExt* ext = nullptr; std::vector<RE::BSFixedString> marks; };
inline std::vector<Gun> guns;
inline std::vector<std::string> preloadQueue;   // preload (below)
inline bool preloadRunning = false;
inline unsigned preloadDone = 0, preloadSteps = 0;
inline std::unordered_map<RE::FormID, std::uint32_t> lastInstance;   // form -> most recently equipped instance id
struct Done { std::uint16_t children = 0; std::array<std::int16_t, hazePack::maxExtPositions> looks{}; };
inline std::unordered_map<RE::NiNode*, Done> done;   // per dressed IED model (every matching object, not the first)
inline bool backAnchor(const RE::NiAVObject* n) {   // one of the listed holster nodes (never the "CME " gear nodes)
    const char* s = n && n->name.c_str() ? n->name.c_str() : nullptr;
    return s && std::find(anchors.begin(), anchors.end(), std::string_view(s)) != anchors.end();
}
inline bool skeletal(const RE::NiAVObject* n) {   // a bone holds the whole body below it (never an IED gun object)
    const char* s = n && n->name.c_str() ? n->name.c_str() : nullptr; if (!s) return false;
    const std::string_view v(s); return v.starts_with("NPC ") || v.starts_with("MOV ") || v.starts_with("CME ") || v.starts_with("x_");
}
inline void collectAnchors(RE::NiAVObject* o, std::vector<RE::NiNode*>& out, int depth = 0) {
    auto n = o ? o->AsNode() : nullptr; if (!n || depth > 48) return;
    if (backAnchor(n)) out.push_back(n);
    for (auto& c : n->GetChildren()) if (c && !hazeWeaponVisuals::lookObject(c.get())) collectAnchors(c.get(), out, depth + 1);
}
inline std::chrono::steady_clock::time_point next{};
// (1.0): the back-display pass (a walk of the player's 3D, the inventory read) runs when something it
// depends on changed since the last pass - the 3D root, the hands, drawn state, the mod instance stamp, a closed menu -
// and in any case once a second (what IED attaches by itself, a pickup without a menu).
struct Signal {
    const RE::NiAVObject* root = nullptr; const RE::TESForm* right = nullptr; const RE::TESForm* left = nullptr; bool drawn = false;
    hazeModRuntime::EventStamp stamp{}; std::uint32_t menus = 0;
    bool operator==(const Signal& o) const { return root == o.root && right == o.right && left == o.left && drawn == o.drawn && stamp == o.stamp && menus == o.menus; }
};
inline Signal lastSignal{};
inline std::chrono::steady_clock::time_point fullAt{};
inline std::atomic_uint32_t menuSerial{0};
inline unsigned logs = 0, globLogs = 0;

inline void init() {
    guns.clear(); lastInstance.clear(); done.clear(); readAnchors();
    const auto add = [](RE::TESObjectWEAP* f) {
        const auto* e = f ? hazeModRuntime::extOf(f) : nullptr; if (!e) return;
        Gun g{f, e, {}};
        for (const auto& p : e->positions) for (const auto& h : p.hides) if (!h.empty()) g.marks.emplace_back(h.c_str());
        if (!g.marks.empty()) guns.push_back(std::move(g));
    };
    for (std::size_t k = 0; k < hazeRegistry::extraCount; ++k) if (hazePacks::isPack(hazeRegistry::originals + k)) add(hazeRegistry::extraForms[k]);
    for (std::size_t i = 0; i < hazeRegistry::originals; ++i) if (hazePacks::replacedSlot(i)) add(hazeRegistry::originalForms[i]);   // REPLACE
    if (!guns.empty()) SKSE::log::info("Favorite looks: {} pack gun(s) with FO4 looks shown on the IED back display", guns.size());
}
inline void session() { done.clear(); next = {}; lastSignal = {}; fullAt = {}; lastInstance.clear(); hazeWeaponVisuals::pinned.clear(); preloadQueue.clear(); preloadRunning = false; }   // instance ids restart per load
inline bool hasAll(RE::NiAVObject* o, const Gun& g) {
    for (const auto& m : g.marks) if (!hazeWeaponVisuals::findBase(o, m)) return false;
    return true;
}
// The model root inside an IED object: the child holding the gun parts (the loaded NIF root), else the object itself.
inline RE::NiNode* modelRoot(RE::NiNode* object, const Gun& g) {
    for (auto& c : object->GetChildren()) if (auto n = c ? c->AsNode() : nullptr; n && !hazeWeaponVisuals::lookObject(n) && hasAll(n, g)) return n;
    return object;
}
using Inventory = RE::TESObjectREFR::InventoryItemMap;
inline Inventory gunInventory(RE::PlayerCharacter* p) {   // one read per pass, the listed pack guns only
    return p->GetInventory([](RE::TESBoundObject& o) { return std::any_of(guns.begin(), guns.end(), [&](const Gun& g) { return g.form == &o; }); });
}
inline std::array<std::int16_t, hazePack::maxExtPositions> looksFor(Inventory& inv, RE::TESObjectWEAP* form) {
    auto it = inv.find(form); if (it == inv.end() || !it->second.second) return hazeModRuntime::noLooks;
    std::uint32_t recent = 0, first = 0; const auto want = lastInstance.find(form->GetFormID());
    if (auto lists = it->second.second->extraLists) for (auto x : *lists) {
        const auto id = hazeModRuntime::idOf(x); if (!id) continue;
        if (!first) first = id;
        if (want != lastInstance.end() && want->second == id) recent = id;
    }
    std::scoped_lock guard(hazeModRuntime::lock);
    const auto* in = hazeModRuntime::find(recent ? recent : first);
    return in && in->weapon == form->GetFormID() ? hazeModRuntime::visualOf(form, in->looks) : hazeModRuntime::noLooks;   // G07-RAIL-01
}
// preload. An Inventory / Favorites menu opens (the game pauses) -> the shown looks of the
// favourited pack guns in the inventory (the IED instance rule) are loaded into the source cache, about 6 ms per step (at least
// one NIF) while the game stays paused, so their first equip loads nothing on a live frame. (1.0): the first step is the
// SKSE task of the menu opening, the next ones run one per input poll (mcm::pausedTick), which the engine keeps doing in menus.
// At most 64 paths; they stay pinned (hazeWeaponVisuals::pinned) until the next preload or a new session.
inline unsigned preloadLogs = 0;
inline bool gamePaused() { auto ui = RE::UI::GetSingleton(); return ui && ui->GameIsPaused(); }
inline void preloadStep() {
    if (!gamePaused()) { preloadRunning = false; preloadQueue.clear(); return; }   // never on a live frame
    const auto start = std::chrono::steady_clock::now(); unsigned n = 0;
    while (!preloadQueue.empty() && (n == 0 || std::chrono::steady_clock::now() - start < std::chrono::milliseconds(6))) {
        const auto path = std::move(preloadQueue.back()); preloadQueue.pop_back(); hazeWeaponVisuals::source(path); ++n;
    }
    // (review B M1): never re-queued as an SKSE task - the queue drains tasks added while it runs, i.e. in the same frame.
    preloadDone += n;
    if (preloadQueue.empty()) { preloadRunning = false; if (preloadLogs < 16) { ++preloadLogs; HAZE_DIAG_INFO("Favorite looks: {} model(s) preloaded in {} step(s)", preloadDone, preloadSteps + 1); } }
    ++preloadSteps;
}
inline void pausedTick() {   // from the input poll; the game thread only (loading screens poll on another thread)
    if (!preloadRunning) return;
    const auto main = RE::Main::GetSingleton(); if (!main || main->threadID != GetCurrentThreadId()) return;
    preloadStep();
}
inline void preloadFavorites() {   // main thread (an SKSE task)
    auto p = RE::PlayerCharacter::GetSingleton(); if (!p || guns.empty()) return;   // a new opening starts over
    preloadRunning = false; preloadDone = preloadSteps = 0;
    auto inv = gunInventory(p);
    std::vector<std::string> paths;
    for (const auto& g : guns) {
        const auto it = inv.find(g.form);
        if (it == inv.end() || it->second.first <= 0 || !it->second.second || !it->second.second->IsFavorited()) continue;
        const auto looks = looksFor(inv, g.form);
        for (std::size_t q = 0; q < g.ext->positions.size() && q < looks.size(); ++q) {
            const auto li = looks[q]; if (li < 0 || static_cast<std::size_t>(li) >= g.ext->looks.size()) continue;
            const auto& nif = g.ext->looks[static_cast<std::size_t>(li)].nif;
            if (!nif.empty() && paths.size() < 64 && std::find(paths.begin(), paths.end(), nif) == paths.end()) paths.push_back(nif);
        }
    }
    hazeWeaponVisuals::pinned = paths;
    preloadQueue.clear();
    for (const auto& x : paths) if (!hazeWeaponVisuals::models.contains(x) && !hazeWeaponVisuals::failed.contains(x)) preloadQueue.push_back(x);
    if (preloadLogs++ < 16) HAZE_DIAG_INFO("Favorite looks: preload {} of {} favourite look model(s)", preloadQueue.size(), paths.size());
    if (!preloadQueue.empty()) { preloadRunning = true; preloadStep(); }
}
// (review P8): the mod window (the game is paused while it is open) - the looks the held pack
// gun now shows (an installed look, or the position's default after a removal) are loaded into the source cache the same way,
// so closing the window does not load them on the first live frame (03:58:10: 18.9 ms). Added to the running queue; never pinned
// (the held gun touches them every frame); at most 64 new paths per call.
inline void preloadHeld() {   // main thread (a mod window task)
    auto p = RE::PlayerCharacter::GetSingleton(); if (!p || !gamePaused()) return;
    auto held = p->GetEquippedObject(false); auto* weapon = held ? held->As<RE::TESObjectWEAP>() : nullptr; if (!weapon) return;
    const auto* ext = hazeModRuntime::extOf(weapon); const auto* in = hazeModRuntime::find(hazeModRuntime::equippedId);
    if (!ext || !in || in->weapon != weapon->GetFormID()) return;
    unsigned added = 0;
    for (std::size_t q = 0; q < ext->positions.size() && q < in->looks.size() && added < 64; ++q) {
        int li = in->looks[q]; const auto& pos = ext->positions[q];
        if (li < 0 && pos.hasDefault) li = pos.defaultLook;
        if (li < 0 || static_cast<std::size_t>(li) >= ext->looks.size()) continue;
        const auto& nif = ext->looks[static_cast<std::size_t>(li)].nif;
        if (nif.empty() || hazeWeaponVisuals::models.contains(nif) || hazeWeaponVisuals::failed.contains(nif) ||
            std::find(preloadQueue.begin(), preloadQueue.end(), nif) != preloadQueue.end()) continue;
        preloadQueue.push_back(nif); ++added;
    }
    if (!added) return;
    if (preloadLogs < 16) { ++preloadLogs; HAZE_DIAG_INFO("Mod window looks: preload {} model(s) of {:08X}", added, weapon->GetFormID()); }
    if (!preloadRunning) { preloadRunning = true; preloadDone = preloadSteps = 0; }
    preloadStep();
}
struct MenuEvents final : RE::BSTEventSink<RE::MenuOpenCloseEvent> {
    RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override {
        if (e && !e->opening) menuSerial.fetch_add(1, std::memory_order_relaxed);   // P4: a closed menu may have changed the inventory
        if (e && e->opening && (e->menuName == RE::InventoryMenu::MENU_NAME || e->menuName == RE::FavoritesMenu::MENU_NAME))
            if (auto t = SKSE::GetTaskInterface()) t->AddTask([] { preloadFavorites(); });
        return RE::BSEventNotifyControl::kContinue;
    }
};
inline MenuEvents menuEvents;
inline bool menuSink = false;
// Main thread, once per update.
inline void update(RE::PlayerCharacter* p, bool ready) {
    if (guns.empty() || !p || !ready) return;
    if (preloadRunning && !gamePaused()) { preloadRunning = false; preloadQueue.clear(); }   // never on a live frame
    if (!menuSink) if (auto ui = RE::UI::GetSingleton()) { ui->AddEventSink<RE::MenuOpenCloseEvent>(&menuEvents); menuSink = true; }
    if (auto a = std::atomic_load(&hazeModRuntime::published); a && a->id && a->weapon) lastInstance[a->weapon] = a->id;   // equipped instance
    const auto now = std::chrono::steady_clock::now(); if (now < next) return;
    next = now + std::chrono::milliseconds(250);
    {   // P4
        const Signal sig{p->Get3D(false), p->GetEquippedObject(false), p->GetEquippedObject(true), p->IsWeaponDrawn(), hazeModRuntime::stamp(), menuSerial.load(std::memory_order_relaxed)};
        if (sig == lastSignal && now < fullAt) return;
        lastSignal = sig; fullAt = now + std::chrono::seconds(1);
    }
    const hazePerf::PhaseSample sample{hazePerf::favoritePass};
    auto root = p->Get3D(false); if (!root) return;
    std::vector<RE::NiNode*> found; collectAnchors(root, found);
    if (found.empty()) return;
    std::vector<std::vector<RE::NiNode*>> groups;   // per holster node; reference mode: beside the node, parent mode: under it
    for (auto ref : found) {
        auto& objects = groups.emplace_back();
        for (auto holder : {ref->parent, static_cast<RE::NiNode*>(ref)}) if (holder)
            for (auto& c : holder->GetChildren()) if (auto n = c ? c->AsNode() : nullptr; n && !backAnchor(n) && !skeletal(n) && !hazeWeaponVisuals::lookObject(n) &&
                std::find(objects.begin(), objects.end(), n) == objects.end()) objects.push_back(n);
    }
    std::optional<Inventory> inventory; std::unordered_map<const RE::TESObjectWEAP*, std::array<std::int16_t, hazePack::maxExtPositions>> resolved;
    const auto resolve = [&](RE::TESObjectWEAP* form) {
        if (const auto at = resolved.find(form); at != resolved.end()) return at->second;
        if (!inventory) inventory = gunInventory(p);
        return resolved.emplace(form, looksFor(*inventory, form)).first->second;
    };
    std::unordered_map<RE::NiNode*, Done> seen;
    for (const auto& g : guns) for (const auto& objects : groups) {   // one object per gun per holster node (the first match there)
        bool any = false;
        for (auto object : objects) {
            if (!hasAll(object, g)) continue;
            auto model = modelRoot(object, g);
            if (seen.contains(model)) continue;
            any = true;
            const auto looks = resolve(g.form);
            const auto kids = static_cast<std::uint16_t>(model->GetChildren().size());
            hazeWeaponVisuals::touchLooks(*g.ext, looks, now);   // an IED display keeps its source models cached
            if (const auto it = done.find(model); it != done.end() && it->second.children == kids && it->second.looks == looks) { seen[model] = it->second; break; }
            hazeWeaponVisuals::applyLooks(model, *g.ext, looks);
            hazeWeaponVisuals::applyFinishes(model, *g.ext, looks);
            // (lights S4): a laser look's beam is off on the back, a folding part shows its default state (the NIF shows both; MODSTATEDEFAULT, else open)
            hazeWeaponVisuals::applyLaser(model, *g.ext, looks, false);
            hazeWeaponVisuals::applyFold(model, *g.ext, looks, hazeModRuntime::packFold(g.ext, looks, 0));
            seen[model] = {static_cast<std::uint16_t>(model->GetChildren().size()), looks};
            if (logs++ < 24) HAZE_DIAG_INFO("Favorite looks: {:08X} back display updated (IED object '{}' at '{}')", g.form->GetFormID(),
                object->name.c_str() ? object->name.c_str() : "", object->parent && object->parent->name.c_str() ? object->parent->name.c_str() : "");
            break;   // the first match only (per holster node)
        }
        (void)any;
    }
    done = std::move(seen);
    // the MODGLOBAL GLOBs of a pack gun that is not in the hand follow the instance its IED display
    // shows (IED type-15 Global conditions, e.g. the Glock Roni kit row) - never a GLOB the gun in the hand also uses.
    auto heldObject = p->GetEquippedObject(false); const auto* held = heldObject ? heldObject->As<RE::TESObjectWEAP>() : nullptr;
    const auto* heldExt = held ? hazeModRuntime::extOf(held) : nullptr;
    auto data = RE::TESDataHandler::GetSingleton();
    // F6: only guns in the inventory write, and each GLOB once per pass (an absent gun wrote 0 over a shared GLOB)
    std::vector<const RE::TESGlobal*> written;
    if (data) for (const auto& g : guns) if (!g.ext->globals.empty() && g.form != held) {
        const auto looks = resolve(g.form);
        if (!inventory) continue;
        if (const auto it = inventory->find(g.form); it == inventory->end() || it->second.first <= 0) continue;   // F6b: a 0 entry = gone
        for (const auto& x : g.ext->globals) {
            bool shared = false; if (heldExt) for (const auto& h : heldExt->globals) shared |= h.local == x.local && hazePack::samePlugin(h.plugin, x.plugin);
            if (shared) continue;
            auto glob = data->LookupForm<RE::TESGlobal>(x.local, x.plugin); if (!glob || std::find(written.begin(), written.end(), glob) != written.end()) continue;
            written.push_back(glob);
            int value = 0;
            for (std::size_t q = 0; q < g.ext->positions.size() && q < looks.size(); ++q) if (g.ext->positions[q].id == x.position) {
                const auto li = looks[q]; if (li >= 0 && static_cast<std::size_t>(li) < g.ext->looks.size()) value = g.ext->looks[static_cast<std::size_t>(li)].oar; }
            if (glob->value != static_cast<float>(value)) { glob->value = static_cast<float>(value);
                if (globLogs < 16) { ++globLogs; HAZE_DIAG_INFO("Favorite looks: {:08X} put away - GLOB {}|{:06X} = {} (its IED display instance)", g.form->GetFormID(), x.plugin, x.local, value); } }
        }
    }
}
}
