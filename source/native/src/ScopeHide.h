#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
// while the Haze sniper scope overlay is shown, the player's own 3D
// (third-person body / equipment and first-person arms / gun) is hidden, so it never covers the scoped view.
// Only the direct children of the two player roots are culled (the roots themselves are left to the engine and to
// other mods). Exactly the nodes this file culled are restored, each only if it is still culled, as soon as the overlay
// is gone (scope off, ADS end, menu, death, view change) and on menu opening / game load.
#include <vector>
namespace hazeScopeHide {
inline std::vector<RE::NiPointer<RE::NiAVObject>> hidden;
inline RE::NiAVObject* third = nullptr;   // identity only (compared, never dereferenced)
inline RE::NiAVObject* first = nullptr;
inline bool on = false;
inline unsigned logs = 0;
inline void restore() {
    unsigned n = 0;
    for (auto& o : hidden) if (o && o->GetAppCulled()) { o->SetAppCulled(false); ++n; }
    if (on && logs++ < 16) HAZE_DIAG_INFO("Scope hide: player 3D restored ({} nodes)", n);
    hidden.clear(); third = first = nullptr; on = false;
}
inline void hideChildren(RE::NiAVObject* root) {
    auto node = root ? root->AsNode() : nullptr; if (!node) return;
    for (auto& c : node->GetChildren()) if (c && !c->GetAppCulled()) { c->SetAppCulled(true); hidden.emplace_back(c); }
}
// Main thread, once per update, after the scope overlay state is known.
inline void update(RE::PlayerCharacter* p, bool scoped) {
    if (!scoped || !p) { if (on) restore(); return; }
    auto t = p->Get3D(false); auto f = p->Get3D(true);
    if (on && (t != third || f != first)) restore();   // the player 3D was rebuilt: hide the new one
    if (on) {   // review L5: what is attached while scoped (e.g. armour by a hotkey) is hidden too
        if (hidden.size() < 512) { hideChildren(t); hideChildren(f); }
        return;
    }
    third = t; first = f; on = true;
    hideChildren(t); hideChildren(f);
    if (logs++ < 16) HAZE_DIAG_INFO("Scope hide: player 3D hidden ({} nodes)", hidden.size());
}
}
