#pragma once
#include "SlidePolicy.h"
#include "CoreView.h"
#include "WeaponVisuals.h"
#include "WeaponVisualRecoil.h"
// V5: drives the slide node of the core pistols (HazeCoreView.txt SLIDE lines) in the player's held gun, both
// views (the player's gun is the same model in both), the akimbo guns each by their own rounds. Main thread, after
// hazeWeaponVisuals::update / updateAkimboLeft. Nothing is saved; a gun change or a rebuilt 3D starts from the current state.
namespace hazeSlide {
struct State { bool held[2]{}; };   // per hand, from the plugin state
inline std::array<Hand, 2> hands{};
inline RE::FormID owner = 0; inline std::uint64_t ownerSession = 0;
inline unsigned logs = 0;
inline bool has(const RE::TESForm* w) {
    if (!w || hazeCoreView::table.slides.empty()) return false; const auto s = hazeRegistry::slotOf(w);
    return s && *s < hazeRegistry::originals && !hazePacks::replacedSlot(*s) && hazeRegistry::originalForms[*s] == w && hazeCoreView::table.slide(w->GetLocalFormID(), 0);
}
inline void shot(const RE::TESForm* w, bool left) { if (has(w)) hands[left ? 1 : 0].shot(hazeVisualRecoil::now()); }
inline void place(RE::NiNode* root, const hazeCoreView::Slide& s, float f) {
    if (!root) return; const auto o = root->GetObjectByName(RE::BSFixedString(s.node.c_str())); if (!o) return;
    const RE::NiPoint3 at{s.rest[0] + s.travel[0] * f, s.rest[1] + s.travel[1] * f, s.rest[2] + s.travel[2] * f};
    if (o->local.translate.x == at.x && o->local.translate.y == at.y && o->local.translate.z == at.z) return;
    o->local.translate = at; RE::NiUpdateData u{}; o->Update(u);
}
inline void leftRoots(RE::NiAVObject* o, std::vector<RE::NiNode*>& out, unsigned depth) {
    auto n = o ? o->AsNode() : nullptr; if (!n || depth > 48 || out.size() >= 8) return;
    if (n->name.c_str() && std::string_view(n->name.c_str()) == hazeAkimboScene::leftRootName) { out.push_back(n); return; }
    for (auto& c : n->GetChildren()) leftRoots(c.get(), out, depth + 1);
}
inline void update(RE::PlayerCharacter* player, const RE::TESForm* w, std::uint64_t session, const State& st) {
    if (!player || !has(w)) { owner = 0; return; }
    const double now = hazeVisualRecoil::now(); const bool first = owner != w->GetFormID() || ownerSession != session;
    if (first) { owner = w->GetFormID(); ownerSession = session; }
    const auto local = w->GetLocalFormID(); const auto *r = hazeCoreView::table.slide(local, 0), *l = hazeCoreView::table.slide(local, 1);
    for (std::size_t h = 0; h < 2; ++h) {
        if (hazeDiagOn() && !first && hands[h].held != st.held[h] && (h == 0 || l) && logs++ < 32) SKSE::log::info("Pistol slide {} {:08X}: {}", h ? "L" : "R", w->GetFormID(), st.held[h] ? "held open" : "closes");
        hands[h].observe(st.held[h], now, first);
    }
    const float a = hands[0].travel(now), b = hands[1].travel(now);
    for (bool view : {false, true}) {
        const auto& biped = player->GetBiped(view); if (!biped) continue;
        for (auto i = static_cast<int>(RE::BIPED_OBJECTS::kHandToHandMelee); i < static_cast<int>(RE::BIPED_OBJECTS::kTotal); ++i) {
            auto& o = biped->objects[i]; if (o.item == w && o.partClone) place(o.partClone->AsNode(), *r, a);
        }
    }
    if (l) for (bool view : {false, true}) if (auto scene = player->Get3D(view); scene && !(view && scene == player->Get3D(false))) {
        // V6 (the left gun showed a closed and an open slide): the engine art and the Haze copy can both hang in one view.
        std::vector<RE::NiNode*> found; leftRoots(scene, found, 0);
        if (static std::size_t last[2]{}; hazeDiagOn() && last[view] != found.size()) { last[view] = found.size(); SKSE::log::info("Pistol slide L: {} left model(s) in the {} view", found.size(), view ? "first" : "third"); }
        for (auto n : found) place(n, *l, b);
    }
}
}
