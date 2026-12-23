#pragma once
#include "MuzzleAnchorPoints.h"
#include "MuzzleWorldPoints.h"
#include "AkimboPolicy.h"
#include "AkimboBridge.h"
#include "WeaponRegistry.h"
#include "ModRuntime.h"   // P5b: the published FO4 looks (muzzle point)
#include "AkimboScenePolicy.h"
#include "AimLock.h"   // the shown (locked) first-person muzzle
#include "DiagLog.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <optional>

namespace hazeMuzzle {
inline std::atomic_bool flashHookReady{false};
inline unsigned sneakLogs = 0;   // (sneak muzzle flash at the body centre)
inline bool sneakDiag(RE::Actor* a) { return hazeDiagOn() && a && a->IsSneaking() && sneakLogs < 24; }   // test builds only

// Owned by the engine thread. The detached marker is only read within the
// synchronous vanilla flash transform. It never joins a scene graph.
inline RE::NiPointer<RE::NiNode> marker;
inline const AnchorPoint* currentPoint = nullptr;
inline bool currentLeft=false;
inline std::atomic<RE::FormID> approvedWeapon{0};

inline bool eligible(RE::Actor* actor) {
    const auto main = RE::Main::GetSingleton();
    return flashHookReady.load(std::memory_order_acquire) && actor &&
        actor == RE::PlayerCharacter::GetSingleton() && main &&
        main->threadID == GetCurrentThreadId();
}

inline bool finite(const RE::NiPoint3& p) {
    return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
}

inline RE::NiAVObject* sceneRoot(RE::Actor* actor){
    const auto camera=RE::PlayerCamera::GetSingleton();
    const bool first=actor==RE::PlayerCharacter::GetSingleton()&&camera&&camera->IsInFirstPerson();
    if(!actor)return nullptr;
    const auto root=actor->Get3D(first);
    return first&&root==actor->Get3D(false)?nullptr:root;
}
inline RE::NiAVObject* handMarker(RE::Actor* actor,bool left){
    const auto root=sceneRoot(actor);
    if(!root||!actor)return nullptr;
    const auto item=actor->GetEquippedObject(false);
    const auto weapon=item?item->As<RE::TESObjectWEAP>():nullptr;
    const auto row=weapon?hazeRegistry::profileOf(weapon):std::nullopt;
    if(!row||!hazeGun::akimbo(variants[*row].id))return nullptr;
    const auto parent=[](RE::NiAVObject* object)->RE::NiAVObject*{return object->parent;};
    const auto name=[](RE::NiAVObject* object){return object->name.c_str()?std::string_view(object->name.c_str()):std::string_view{};};
    const auto find=[](RE::NiAVObject* object,std::string_view key)->RE::NiAVObject*{
        return object?object->GetObjectByName(RE::BSFixedString(key.data())):nullptr;
    };
    RE::NiAVObject* right=nullptr;RE::NiAVObject* magic=nullptr;
    if(left){magic=find(root,hazeAkimboScene::leftMagicName);}
    else{
        // Ancestry is authoritative even when a biped-loop flag identifies a
        // detached/opposite rig. Inspect the two constant-size weapon slots.
        for(bool first:{false,true}){
          const auto& biped=actor->GetBiped(first);
          if(biped){
            const auto& held=biped->objects[RE::BIPED_OBJECTS::kCrossbow];
            if(held.item==weapon&&held.partClone&&hazeAkimboScene::beneath<RE::NiAVObject>(held.partClone.get(),root,parent)){
                right=hazeAkimboScene::activeRightModel<RE::NiAVObject>(held.partClone.get(),
                    [](RE::NiAVObject* object,auto visit){if(auto node=object->AsNode())for(auto& child:node->GetChildren())visit(child.get());},name);
                break;
            }
          }
        }
    }
    // The same marker name may exist in an IED holster model. Never search the
    // whole actor for it: only the real held biped clone / left magic subtree.
    auto marker=hazeAkimboScene::heldMarker(root,right,magic,left,find,parent);
    return marker&&marker->parent&&finite(marker->world.translate)?marker:nullptr;
}

inline RE::NiAVObject* leftMarker(RE::Actor* actor){return handMarker(actor,true);}

inline std::optional<RE::NiPoint3> worldPoint(RE::Actor* actor, RE::TESObjectWEAP* weapon,
                                            const AnchorPoint& p) {
    if(hazeAkimbo::weapon(weapon->GetLocalFormID())){
        const auto node=handMarker(actor,currentLeft);
        if(!node||!node->parent||!finite(node->world.translate))return {};
        return node->world.translate;
    }
    const auto biped = actor->GetCurrentBiped();
    if (!biped || !biped->root)
        { if (sneakDiag(actor)) { ++sneakLogs; HAZE_DIAG_INFO("Muzzle sneak: no current biped"); } return {}; }
    const auto& equipped = biped->objects[RE::BIPED_OBJECTS::kCrossbow];
    const auto model = equipped.partClone.get();
    if (equipped.item != weapon || !model || !model->parent)
        { if (sneakDiag(actor)) { ++sneakLogs; HAZE_DIAG_INFO("Muzzle sneak: crossbow slot item={:08X} model={} parent={}", equipped.item ? equipped.item->GetFormID() : 0, model != nullptr, model && model->parent); } return {}; }
    const auto& world = model->world;
    if (!std::isfinite(world.scale) || world.scale < 0.01f || world.scale > 4.f)
        { if (sneakDiag(actor)) { ++sneakLogs; HAZE_DIAG_INFO("Muzzle sneak: model scale {}", world.scale); } return {}; }
    const auto position = world * RE::NiPoint3{p.x, p.y, p.z};
    if (!finite(position)) return std::nullopt;
    // a first-person model below the locked hands pivot - the muzzle where the gun is shown.
    if (actor == RE::PlayerCharacter::GetSingleton()) if (const auto shown = hazeAimLock::shownFirst(model, position)) return shown;
    return position;
}

inline std::optional<RE::NiPoint3> point(RE::Actor* actor, RE::TESObjectWEAP* weapon) {
    if (!eligible(actor))
        return {};
    currentPoint = nullptr;
    if (!weapon)
        return {};
    const auto slot = hazeRegistry::slotOf(weapon);
    if (slot && hazePacks::modelOf(*slot)) {   // P3: the pack's MUZZLE point in its own model frame (REPLACE too)
        const auto* g = hazePacks::modelOf(*slot);
        if (!g) return {};
        // P5b: an installed look's MODANCHOR muzzle point (last position wins) replaces the gun's MUZZLE point.
        std::optional<std::array<float, 3>> muzzle = g->muzzle;
        // barrel length (bare muzzle), a device follows its parent position (hazePack::muzzlePoint, also the flashlight)
        if (g->ext) if (const auto a = std::atomic_load(&hazeModRuntime::published); a && a->weapon == weapon->GetFormID()) muzzle = hazePack::muzzlePoint(*g, a->looks);
        if (!muzzle) { if (sneakDiag(actor)) { ++sneakLogs; HAZE_DIAG_INFO("Muzzle sneak: pack gun {:08X} has no muzzle point", weapon->GetFormID()); } return {}; }
        static std::array<AnchorPoint, hazeRegistry::slots> packPoints{};
        auto& ap = packPoints[*slot];
        ap = AnchorPoint{weapon->GetLocalFormID(), (*muzzle)[0], (*muzzle)[1], (*muzzle)[2]};
        currentLeft = false;
        const auto p = worldPoint(actor, weapon, ap);
        if (!p) return {};
        if (!marker) marker.reset(RE::NiNode::Create(0));
        if (!marker) return {};
        currentPoint = &ap; return p;
    }
    if (!slot || *slot >= hazeRegistry::originalForms.size() || hazeRegistry::originalForms[*slot] != weapon)
        return {};
    auto local = weapon->GetLocalFormID();
    currentLeft=hazeAkimbo::weapon(local)&&hazeAkimbo::leftFor(weapon->GetFormID());
    if(hazeAkimbo::weapon(local)){
        static constexpr AnchorPoint akimbo{hazeAkimbo::local,0,0,0};
        const auto p=worldPoint(actor,weapon,akimbo);if(!p)return {};
        if(!marker)marker.reset(RE::NiNode::Create(0));if(!marker)return {};
        currentPoint=&akimbo;return p;
    }
    const auto row = std::lower_bound(points.begin(), points.end(), local,
        [](const AnchorPoint& p, unsigned id) { return p.local < id; });
    if (row == points.end() || row->local != local)
        return {};
    const auto p = worldPoint(actor, weapon, *row);
    if (!p)
        return {};
    if (!marker)
        marker.reset(RE::NiNode::Create(0));
    if (!marker)
        return {};
    currentPoint = &*row;
    return p;
}

// V8: does the actor's held clone come from the gun's world model file (MODL), not the in-hand one (WNAM)?
inline bool heldWorldFile(RE::Actor* actor, const WorldPoint& two) {
    const auto biped = actor->GetCurrentBiped();
    const auto model = biped ? biped->objects[RE::BIPED_OBJECTS::kCrossbow].partClone.get() : nullptr;
    if (!model) return false;
    float radius = 0; RE::NiPoint3 at{};
    RE::BSVisit::TraverseScenegraphGeometries(model, [&](RE::BSGeometry* g) {
        const auto& b = g->GetModelData().modelBound; const float r = b.radius * g->world.scale;
        if (r > radius) { radius = r; at = model->world.Invert() * (g->world * b.center); }
        return RE::BSVisit::BSVisitControl::kContinue;
    });
    const bool world = radius > 0 && worldFile(two, at.x, at.y, at.z);
    static std::array<bool, worldPoints.size()> told{}; auto& t = told[static_cast<std::size_t>(&two - worldPoints.data())];
    if (!t) { t = true; HAZE_DIAG_INFO("Haze NPC muzzle gun={:X} model={} centre=({:.2f},{:.2f},{:.2f})", two.local, world ? "world" : "in-hand", at.x, at.y, at.z); }
    return world;
}

// the muzzle of a gun an NPC holds (NPC gun AI shots: origin + flash). The base gun's
// point (no looks: an NPC holds the base gun) in the held third-person model: a pack gun's MUZZLE (its MODL = its WNAM model,
// checked for all 40 pack guns), a core gun's table point; 13 core guns have a separate _tp / 1stperson pair (V8: worldPoints). Akimbo guns: none. Main thread only.
inline std::optional<RE::NiPoint3> npcPoint(RE::Actor* actor, RE::TESObjectWEAP* weapon) {
    const auto main = RE::Main::GetSingleton();
    if (!actor || !weapon || actor == RE::PlayerCharacter::GetSingleton() || !main || main->threadID != GetCurrentThreadId()) return {};
    if (hazeAkimbo::weapon(weapon->GetLocalFormID())) return {};
    const auto slot = hazeRegistry::slotOf(weapon);
    if (!slot) return {};
    if (const auto* g = hazePacks::modelOf(*slot)) {
        if (!g->muzzle) return {};
        const AnchorPoint ap{weapon->GetLocalFormID(), (*g->muzzle)[0], (*g->muzzle)[1], (*g->muzzle)[2]};
        return worldPoint(actor, weapon, ap);
    }
    if (*slot >= hazeRegistry::originalForms.size() || hazeRegistry::originalForms[*slot] != weapon) return {};
    const auto local = weapon->GetLocalFormID();
    // V8 (minigun NPCs looked as if they did not fire): 13 core guns have two model files. The held clone tells which
    // one it is (centre of its largest shape); the muzzle is taken in that file's frame.
    if (const auto* two = worldPoint14(local); two && heldWorldFile(actor, *two))
        return worldPoint(actor, weapon, AnchorPoint{local, two->muzzle[0], two->muzzle[1], two->muzzle[2]});
    const auto row = std::lower_bound(points.begin(), points.end(), local, [](const AnchorPoint& p, unsigned id) { return p.local < id; });
    if (row == points.end() || row->local != local) return {};
    return worldPoint(actor, weapon, *row);
}

inline void commit(RE::Actor* actor, RE::TESObjectWEAP* weapon, bool useAnchor) {
    if (!eligible(actor))
        return;
    approvedWeapon.store(useAnchor && currentPoint && weapon ? weapon->GetFormID() : 0,
        std::memory_order_relaxed);
}

inline void reset() { approvedWeapon.store(0, std::memory_order_relaxed); }

inline RE::NiNode* flashNode(RE::Actor* actor, RE::TESObjectWEAP* weapon) {
    if (!eligible(actor) || !marker || !currentPoint || !weapon ||
        approvedWeapon.load(std::memory_order_relaxed) != weapon->GetFormID())
        return nullptr;
    const auto p = worldPoint(actor, weapon, *currentPoint);
    if (!p)
        return nullptr;
    marker->world.translate = *p;
    if (sneakDiag(actor)) {
        ++sneakLogs;
        const auto biped = actor->GetCurrentBiped();
        const auto model = biped ? biped->objects[RE::BIPED_OBJECTS::kCrossbow].partClone.get() : nullptr;
        const auto at = actor->GetPosition();
        HAZE_DIAG_INFO("Muzzle sneak flash gun={:08X} point=({:.1f},{:.1f},{:.1f}) model=({:.1f},{:.1f},{:.1f}) actor=({:.1f},{:.1f},{:.1f}) local=({:.1f},{:.1f},{:.1f})",
            weapon->GetFormID(), p->x, p->y, p->z, model ? model->world.translate.x : 0.f, model ? model->world.translate.y : 0.f, model ? model->world.translate.z : 0.f,
            at.x, at.y, at.z, currentPoint->x, currentPoint->y, currentPoint->z);
    }
    static bool logged = false;
    if (!logged) {
        logged = true;
        HAZE_DIAG_INFO("Haze muzzle trial: first relocated flash gun={:08X}",weapon->GetFormID());
    }
    return marker.get();
}
}
