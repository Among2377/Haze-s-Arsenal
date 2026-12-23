#pragma once
#include "DiagLog.h"
#include "MagazineVisualState.h"
#include "MagazineVisualModels.h"
#include "MagazineDropModels.h"
#include "MagazineHandPoses.h"
#include "AkimboMagazineModels.h"
#include "MagazineDropVisual.h"
#include "CasingVisual.h"
#include "WeaponVisuals.h"
#include "PartMotionBridge.h"

namespace hazeMagazineVisual {
// (0.99.9): the reload sequence is now
//   out   the magazine geometry is hidden on the gun and a copy falls to the ground (MagazineDropVisual.h)
//   hand  a fresh magazine appears in the support hand (only clips that carry the marker)
//   in    the hand copy is removed and the gun shows its magazine again
// in first person (camera 0) as well as third person (camera 9).
constexpr bool viewSupported(int camera) { return camera == 0 || camera == 9; }
struct Request {
    bool firstPerson = false;   // which player scene the reload runs in
    bool hand = false;          // the "hand" marker has been seen
    std::uint64_t drops = 0;    // Sequence::drops: one dropped magazine per accepted "out"
    bool dropEnabled = true;    // MCM: show dropped magazines
    std::uint64_t session = 0;
    std::uint8_t handPose = 0;  // Sequence::handPose
    bool akimboLeft = false;    // Akimbo: the left pistol is the one being reloaded
};
inline std::uint32_t localOf(const RE::TESObjectWEAP* weapon) {
    auto slot = hazeRegistry::slotOf(weapon);
    if (slot && hazePacks::replacedSlot(*slot)) return 0;   // a replaced core gun - the core magazine specs fit the old model only
    // External keyword weapons sharing a gameplay profile do not inherit these meshes. a pack gun
    // with VISUAL|base uses its base gun's piece specs (and its clips' HazeMagVisual events); matches() (vertex /
    // triangle counts) still leaves a different model untouched.
    if (slot && hazePacks::isPack(*slot)) return hazePacks::baseVisual(*slot) ? variants[hazeRegistry::profileOfSlot(*slot)].id : 0;
    return slot && *slot < hazeRegistry::originalForms.size() ? variants[*slot].id : 0;
}
inline constexpr std::uint32_t akimboLocal = 0x001031;
// P3: a pack gun's own magazine visual (MAGAZINE / MAGPIECE), built once per slot from its frozen definition.
// an installed look with its own magazine (MODANCHOR magazine / magpiece, last
// position wins) replaces it; one spec per (slot, look), kept for the process (pointers stay valid for an active sequence).
struct PackSpec { std::vector<PieceSpec> pieces; ModelSpec model{}; DropShape drop{}; bool built = false; int look = -1; std::string lookId; };   // which look
inline const PackSpec* packSpec(const RE::TESObjectWEAP* weapon) {
    const auto slot = hazeRegistry::slotOf(weapon);
    const auto* g = slot ? hazePacks::modelOf(*slot) : nullptr;   // a REPLACE entry's MAGAZINE too
    if (!g) return nullptr;
    const hazePack::Magazine* chosen = g->magazine ? &*g->magazine : nullptr; int lookIndex = -1;
    if (g->ext) if (const auto a = std::atomic_load(&hazeModRuntime::published); a && a->weapon == weapon->GetFormID())
        for (std::size_t p = 0; p < g->ext->positions.size() && p < a->looks.size(); ++p)
            if (const auto li = a->looks[p]; li >= 0 && static_cast<std::size_t>(li) < g->ext->looks.size() && g->ext->looks[static_cast<std::size_t>(li)].magazine) {
                chosen = g->ext->looks[static_cast<std::size_t>(li)].magazine.get(); lookIndex = li; }
    if (!chosen) return nullptr;
    static std::mutex guard; static std::unordered_map<std::uint64_t, std::unique_ptr<PackSpec>> specs;   // event thread + main thread
    std::scoped_lock lock(guard);
    auto& slotSpec = specs[(static_cast<std::uint64_t>(*slot) << 32) | static_cast<std::uint32_t>(lookIndex + 1)];
    if (!slotSpec) slotSpec = std::make_unique<PackSpec>();
    auto& s = *slotSpec;
    if (!s.built) {
        const auto& m = *chosen;
        for (const auto& p : m.pieces) s.pieces.push_back({p.shape.c_str(), static_cast<std::uint16_t>(p.vertices), static_cast<std::uint16_t>(std::min(p.triangles, 65535u)), p.body.c_str(), p.mag.c_str()});
        s.model = {weapon->GetLocalFormID(), "", m.donor.c_str(), s.pieces.data(), s.pieces.size()};
        const auto& d = m.drop;
        s.drop = {m.piece, {d[0], d[1], d[2]}, {d[3], d[4], d[5]}, {d[6], d[7], d[8]}, d[9], d[10], d[11]};
        s.look = lookIndex; s.lookId = lookIndex >= 0 ? g->ext->looks[static_cast<std::size_t>(lookIndex)].id : std::string("gun");
        s.built = true;
    }
    return &s;
}
// The Haze magazine display can run for this weapon (hide / drop / hand / kept-out).
inline bool supported(const RE::TESObjectWEAP* weapon) {
    if (hazePartMotionBridge::ownsMagazine(weapon)) return false;   // part-motion clips own the magazine
    if (packSpec(weapon)) return true;
    const auto local = localOf(weapon);
    if (local == akimboLocal) return true;   // drop only
    for (const auto& spec : modelSpecs) if (local && spec.local == local) return true;
    return false;
}
// the HazeMagVisualOut / Hand / In markers count for this weapon (rounds leave at out, sounds, cancel
// rules): the Haze display runs, or the part-motion clips own the magazine.
inline bool markers(const RE::TESObjectWEAP* weapon) { return supported(weapon) || hazePartMotionBridge::ownsMagazine(weapon); }
inline RE::NiAVObject* geometry(RE::NiAVObject* object, const RE::BSFixedString& name) {
    if (!object) return nullptr;
    if (object->name == name && (object->AsTriShape() || object->AsNiTriShape())) return object;
    if (auto node = object->AsNode()) for (auto& child : node->GetChildren())
        if (auto found = geometry(child.get(), name)) return found;
    return nullptr;
}
inline bool matches(RE::NiAVObject* object, const PieceSpec& spec) {
    if (auto shape = object ? object->AsTriShape() : nullptr) {
        const auto& data = shape->GetTrishapeRuntimeData();
        return data.vertexCount == spec.vertices && data.triangleCount == spec.triangles;
    }
    if (auto shape = object ? object->AsNiTriShape() : nullptr) {
        auto data = shape->GetRuntimeData().spModelData;
        auto triangles = data ? netimmerse_cast<RE::NiTriBasedGeomData*>(data.get()) : nullptr;
        return triangles && data->vertices == spec.vertices && triangles->GetRuntimeData().numTriangles == spec.triangles;
    }
    return false;
}
// Main thread only. No WEAP/NIF, ammo, reload time or save mutations.
// Prepare every copy first; any failure restores the entire visual transaction.
class Display {
    struct Piece {
        RE::NiPointer<RE::NiAVObject> original, body, carried;
        RE::NiPointer<RE::NiAVObject> magazineSource;   // geometry the hand copy is cloned from
        RE::NiTransform handLocal;                      // the magazine in the hand's space when it was gripped in the gun
        RE::NiTransform weaponLocal;                    // the magazine in the Weapon bone's space (rigid); for table poses
        bool weaponKnown = false;
        RE::NiTransform heldLocal;                      // where the hand holds it (hand space), before the orientation lock
    };
public:
    [[nodiscard]] bool active() const { return !pieces.empty(); }
    void update(RE::PlayerCharacter* player, const RE::TESObjectWEAP* weapon, std::uint64_t generation, const Request& request = {}) {
        if (active() && (owner != generation || !player || !weapon || first != request.firstPerson || left != (request.akimboLeft && localOf(weapon) == akimboLocal) ||
            !sameWeapon3D(player, weapon))) restore();
        if (active()) {
            for (auto& p : pieces) p.original->SetAppCulled(true);
            if (request.hand && !handShown && localOf(weapon) != akimboLocal) showHand(player, weapon, request.handPose);
            else if (handShown) follow();
            return;
        }
        if (!player || !weapon || attempted == generation) return;
        attempted = generation; first = request.firstPerson;
        auto scene = player->Get3D(first);
        if (!scene || (first && scene == player->Get3D(false))) return;   // an unloaded first-person rig is not a real first view
        const auto local = localOf(weapon);
        const bool akimbo = local == akimboLocal; left = akimbo && request.akimboLeft;
        RE::NiNode* model = nullptr;
        if (left) {
            static const RE::BSFixedString leftRootName("HazeAkimboLeftRoot");
            auto object = scene->GetObjectByName(leftRootName); model = object ? object->AsNode() : nullptr;
        } else {
            auto root = weaponRoot(player, weapon, scene); model = root ? root->AsNode() : nullptr;
        }
        if (!model) return;
        std::string_view selectedModel;
        if (!left) for (auto& child : model->GetChildren()) if (hazeWeaponVisuals::ours(child.get())) {
            model = child->AsNode(); if (!model) return;
            selectedModel = std::string_view(child->name.c_str()).substr(hazeWeaponVisuals::prefix.size());
            break;
        }
        const ModelSpec* spec = nullptr; const DropShape* shape = nullptr; const PackSpec* pack = nullptr;
        if (akimbo) {
            // Right: the weapon-visual clone must be the Akimbo right model; left: the left root itself.
            if (left) { spec = &akimboSpecs[1]; shape = &akimboDropShapes[1]; }
            else if (selectedModel == akimboSpecs[0].model) { spec = &akimboSpecs[0]; shape = &akimboDropShapes[0]; }
        } else if (const auto* own = packSpec(weapon)) { spec = &own->model; shape = &own->drop; pack = own;   // P3
        } else for (std::size_t i = 0; i < std::size(modelSpecs); ++i) {
            const auto& candidate = modelSpecs[i];
            if (candidate.local == local && (selectedModel.empty() || selectedModel == candidate.model)) { spec = &candidate; shape = &dropShapes[i]; break; }
        }
        if (!spec || !shape) return;
        warnLook = pack ? pack->look : -2;   // skip warnings per (gun, look)
        if (hazeDiagOn() && pack && specLogs++ < 32) SKSE::log::info("Magazine visual gun={:06X} spec {} pieces={} firstPerson={}", local, pack->lookId, spec->count, first);
        static const RE::BSFixedString handName("NPC L Hand [LHnd]");
        auto handObject = scene->GetObjectByName(handName);
        auto handNode = handObject ? handObject->AsNode() : nullptr;
        static const RE::BSFixedString weaponBoneName("Weapon");
        auto weaponBone = scene->GetObjectByName(weaponBoneName);
        auto donor = hazeWeaponVisuals::source(spec->donor);
        if (!donor) { warn(local, "donor model missing"); return; }
        std::vector<Piece> prepared;
        std::vector<hazeMagazineDrop::Part> dropped;
        for (std::size_t i = 0; i < spec->count; ++i) {
            const auto& ps = spec->pieces[i]; auto original = geometry(model, RE::BSFixedString(ps.shape));
            if (!matches(original, ps) || original->GetAppCulled() || !original->parent) {
                warn(local, "geometry absent, hidden or incompatible"); return;
            }
            for (auto parent = original->parent; parent && parent != scene; parent = parent->parent)
                if (parent->GetAppCulled()) return;
            Piece p; p.original.reset(original);
            if (*ps.body) p.body = clone(geometry(donor, RE::BSFixedString(ps.body)), "HazeMagazineBody");
            // Preserve the already-tested whole-shape HK416 mesh path.
            // a pack piece whose magazine shape is the gun's own shape clones what the gun shows (its look
            // and finish swaps), not the donor file; the HK416 whole-shape path is the same.
            const bool shown = local == 0x801 || (pack && !*ps.body && std::string_view(ps.mag) == std::string_view(ps.shape));
            p.magazineSource.reset(shown ? original : geometry(donor, RE::BSFixedString(ps.mag)));
            if (!p.magazineSource || (*ps.body && !p.body)) { warn(local, "clone failed"); return; }
            if (p.body) p.body->local = original->local;
            if (handNode) p.handLocal = handNode->world.Invert() * original->world;
            if (weaponBone) { p.weaponLocal = weaponBone->world.Invert() * original->world; p.weaponKnown = true; }
            if (request.dropEnabled) {
                auto falling = clone(p.magazineSource.get(), "Haze_DroppedMagazine");
                if (falling) dropped.push_back({std::move(falling), original->world});
            }
            prepared.push_back(std::move(p));
        }
        pieces = std::move(prepared); owner = generation; activeModel.reset(model); hand.reset(handNode); handShown = false;
        dropShape = shape;
        RE::NiUpdateData update{};
        for (auto& p : pieces) if (p.body) {
            auto parent = p.original->parent; parent->AttachChild(p.body.get(), true);
            if (p.body->parent != parent) { restore(); return; }
            p.body->Update(update);
        }
        // The box of the magazine in world space, from the generated table (same row as the model spec).
        if (request.dropEnabled && dropped.size() == pieces.size() && droppedSerial != request.drops) {
            droppedSerial = request.drops;
            const auto& box0 = *dropShape;
            if (box0.piece < pieces.size()) {
                const auto& world = pieces[box0.piece].original->world;
                const auto at = [&](const float v[3], bool position) {
                    const hazeMagazineDrop::V3 local{v[0], v[1], v[2]};
                    auto turned = hazeMagazineDrop::apply(world.rotate, position ? local * world.scale : local);
                    return position ? turned + hazeMagazineDrop::point(world.translate) : hazeMagazineDrop::unit(turned);
                };
                hazeMagazineDrop::Box box;
                box.center = at(box0.center, true); box.longAxis = at(box0.longAxis, false); box.thinAxis = at(box0.thinAxis, false);
                box.halfLong = box0.halfLong * world.scale; box.halfMid = box0.halfMid * world.scale; box.halfThin = box0.halfThin * world.scale;
                hazeMagazineDrop::display.spawn(player, std::move(dropped), box, request.session, hazeCasing::settings);
            }
        }
        for (auto& p : pieces) p.original->SetAppCulled(true);
        SKSE::log::debug("Magazine visual detached gun={:06X} pieces={} generation={} firstPerson={}", local, pieces.size(), generation, first);
        if (request.hand && !akimbo) showHand(player, weapon, request.handPose);
    }
private:
    static RE::NiPointer<RE::NiAVObject> clone(RE::NiAVObject* original, const char* name) {
        auto object = original ? original->Clone() : nullptr;
        RE::NiPointer<RE::NiAVObject> copy(object ? netimmerse_cast<RE::NiAVObject*>(object) : nullptr);
        if (copy) { hazeWeaponVisuals::stripCollision(copy.get()); copy->name = name; copy->SetAppCulled(false); }
        return copy;
    }
    // The fresh magazine: appears in the support hand in the grip it had when the old one was pulled.
    void showHand(RE::PlayerCharacter* player, const RE::TESObjectWEAP* weapon, std::uint8_t pose) {
        handShown = true;   // one attempt per sequence
        // Pose 0: as gripped when the magazine left the gun. Pose N: the measured relation of the Weapon bone to the hand
        // at the seating frame of that reload family, so the hand copy meets the gun's magazine exactly at "in".
        // a pack gun's own MAGHAND N (+ installed looks' maghand offsets) comes first.
        std::optional<hazePack::HandSeat> packSeat;
        if (pose > 0) if (const auto slot = hazeRegistry::slotOf(weapon)) if (const auto* g = hazePacks::modelOf(*slot)) {
            const auto a = std::atomic_load(&hazeModRuntime::published);
            packSeat = hazePack::handSeat(*g, a && weapon && a->weapon == weapon->GetFormID() ? a->looks : hazeModRuntime::noLooks, pose);
        }
        RE::NiTransform seat; const bool table = packSeat || (pose > 0 && pose < std::size(handPoses));
        if (pose > 0 && !table) return;
        if (packSeat) {
            seat.rotate = hazeMagazineDrop::matrix({packSeat->q[0], packSeat->q[1], packSeat->q[2], packSeat->q[3]});
            seat.translate = {packSeat->t[0], packSeat->t[1], packSeat->t[2]}; seat.scale = 1.f;
            if (seatLogs++ < 8) HAZE_DIAG_INFO("Magazine visual: pack seat {} t=({:.3f},{:.3f},{:.3f})", pose, packSeat->t[0], packSeat->t[1], packSeat->t[2]);
        } else if (table) {
            const auto& hp = handPoses[pose];
            seat.rotate = hazeMagazineDrop::matrix({hp.quaternion[0], hp.quaternion[1], hp.quaternion[2], hp.quaternion[3]});
            seat.translate = {hp.translation[0], hp.translation[1], hp.translation[2]}; seat.scale = 1.f;
        }
        auto scene = player ? player->Get3D(first) : nullptr;
        if (!hand || !scene || !hazeWeaponVisuals::descends(hand.get(), scene)) return;
        RE::NiUpdateData update{};
        for (auto& p : pieces) {
            p.carried = clone(p.magazineSource.get(), "HazeCarriedMagazine");
            if (!p.carried) continue;
            if (table && !p.weaponKnown) { p.carried.reset(); continue; }
            p.heldLocal = table ? seat * p.weaponLocal : p.handLocal;
            p.carried->local = p.heldLocal;
            hand->AttachChild(p.carried.get(), true);
            if (p.carried->parent != hand.get()) { p.carried.reset(); continue; }
            p.carried->Update(update);
        }
        follow();
    }
    // step 2b: keep the held copy parallel to the well. Its centre goes where the hand holds it; its rotation
    // is the gun magazine's. The gun's pieces are hidden, so their world transform is taken from the parent each frame.
    void follow() {
        if (!hand || !dropShape) return;
        const auto& shape = *dropShape;
        if (shape.piece >= pieces.size()) return;
        const auto& anchor = pieces[shape.piece];
        if (!anchor.carried || !anchor.original || !anchor.original->parent) return;
        const auto gunWorld = [](const Piece& p) { return p.original->parent->world * p.original->local; };
        const RE::NiPoint3 center{shape.center[0], shape.center[1], shape.center[2]};
        const auto held = hand->world * anchor.heldLocal;
        const auto heldCenter = held * center;
        auto desired = gunWorld(anchor);
        const auto gun = desired;
        desired.translate = heldCenter - gun.rotate * (center * gun.scale);
        const auto delta = desired * gun.Invert();
        const auto toHand = hand->world.Invert();
        RE::NiUpdateData update{};
        for (auto& p : pieces) {
            if (!p.carried || !p.original || !p.original->parent || p.carried->parent != hand.get()) continue;
            p.carried->local = toHand * (delta * gunWorld(p));
            p.carried->Update(update);
        }
    }
    void warn(std::uint32_t local, const char* reason) {
        if (warned.insert((static_cast<std::uint64_t>(local) << 16) ^ static_cast<std::uint16_t>(warnLook)).second)   // per (gun, look)
            SKSE::log::warn("Magazine visual skipped gun={:06X} look={}: {} (reload unaffected)", local, warnLook, reason);
    }
    static RE::NiAVObject* weaponRoot(RE::PlayerCharacter* player, const RE::TESObjectWEAP* weapon, const RE::NiAVObject* scene) {
        if (!player || !scene) return nullptr;
        for (bool view : {false, true}) {
            const auto& biped = player->GetBiped(view); if (!biped) continue;
            for (auto i = static_cast<int>(RE::BIPED_OBJECTS::kHandToHandMelee); i < static_cast<int>(RE::BIPED_OBJECTS::kTotal); ++i) {
                const auto& slot = biped->objects[i];
                if (slot.item == weapon && hazeWeaponVisuals::descends(slot.partClone.get(), scene)) return slot.partClone.get();
            }
        }
        return nullptr;
    }
    bool sameWeapon3D(RE::PlayerCharacter* player, const RE::TESObjectWEAP* weapon) const {
        auto scene = player->Get3D(first);
        if (left) {   // the left pistol is not under the weapon slot
            if (!scene || !activeModel || !activeModel->parent || activeModel->GetAppCulled() || !hazeWeaponVisuals::descends(activeModel.get(), scene)) return false;
            for (const auto& p : pieces)
                if (!hazeWeaponVisuals::descends(p.original.get(), activeModel.get()) || (p.body && !hazeWeaponVisuals::descends(p.body.get(), activeModel.get()))) return false;
            return true;
        }
        auto root = weaponRoot(player, weapon, scene);
        if (!root || !hazeWeaponVisuals::descends(activeModel.get(), root) || activeModel->GetAppCulled()) return false;
        for (const auto& p : pieces) {
            if (!hazeWeaponVisuals::descends(p.original.get(), activeModel.get()) ||
                (p.carried && !hazeWeaponVisuals::descends(p.carried.get(), scene)) ||
                (p.body && !hazeWeaponVisuals::descends(p.body.get(), activeModel.get()))) return false;
        }
        return true;
    }
    void restore() {
        // if the weapon model was swapped while the magazine was out (a part installed in the
        // modification window), the original shapes directly under the weapon root are hidden by that rule and
        // must stay hidden; name toggles are re-applied by the next weapon-visual pass.
        bool swapped = false;
        if (auto root = activeModel ? activeModel->AsNode() : nullptr; root && !left && !hazeWeaponVisuals::ours(root))
            for (auto& child : root->GetChildren()) if (hazeWeaponVisuals::ours(child.get())) { swapped = true; break; }
        for (auto& p : pieces) {
            if (p.original) p.original->SetAppCulled(swapped && p.original->parent == activeModel.get());
            for (auto object : {p.body.get(), p.carried.get()}) if (object && object->parent) object->parent->DetachChild(object);
        }
        pieces.clear(); activeModel.reset(); hand.reset(); handShown = false; owner = 0; dropShape = nullptr; left = false;
        attempted = 0;   // a rebuilt 3D is set up again for the same reload or no-magazine state; drops are counted separately
        ++hazeWeaponVisuals::seenState;
    }
    std::uint64_t attempted = 0, owner = 0, droppedSerial = 0;
    const DropShape* dropShape = nullptr;
    bool left = false;   // Akimbo left pistol
    bool first = false, handShown = false;
    std::vector<Piece> pieces;
    RE::NiPointer<RE::NiAVObject> activeModel;
    RE::NiPointer<RE::NiNode> hand;
    std::unordered_set<std::uint64_t> warned; int warnLook = -2; unsigned specLogs = 0;
    unsigned seatLogs = 0;   // R03
};
inline Display display;
// (MCM [NpcGun] bMagazines, default off): an NPC's reload drops a copy of its magazine. The NPC's gun
// keeps showing its magazine (no hide / hand copy for NPCs); the copy falls from where the magazine sits on the NPC's
// third-person gun, with the player's drop count / lifetime. Main thread. Same model tables and checks as the player's drop:
// a model whose pieces do not match (other mesh, part-motion clips own the magazine, revolvers, shell feed) drops nothing.
// (gun pack request, - NPC reloads): the NPC's gun shows
// no magazine while it is out, like the player's - the magazine pieces of its third-person gun are culled and a piece that
// shares its shape with the body gets the donor's magazine-less body. hazeNpcVisual owns the record and puts everything back
// (the new magazine seated, reload complete or cancelled, weapon change / sheathe / 3D rebuilt / dead / away / option off).
struct NpcHidden {
    RE::NiPointer<RE::NiNode> model;
    std::vector<RE::NiPointer<RE::NiAVObject>> originals, bodies;
    [[nodiscard]] bool active() const { return !originals.empty(); }
    void reapply() const { for (const auto& o : originals) if (o && !o->GetAppCulled()) o->SetAppCulled(true); }
    void restore() {
        for (const auto& o : originals) if (o && o->GetAppCulled()) o->SetAppCulled(false);
        for (const auto& b : bodies) if (b && b->parent) b->parent->DetachChild(b.get());
        originals.clear(); bodies.clear(); model.reset();
    }
};
inline bool npcDrop(RE::PlayerCharacter* player, RE::Actor* a, const RE::TESObjectWEAP* weapon, const hazeCasing::Settings& config, NpcHidden* hide = nullptr) {
    if (!player || !a || !weapon || !a->Is3DLoaded() || a->IsDead()) return false;
    if (const auto* g = hazePartMotionBridge::resolveUncached(weapon); g && g->magazine == hazePartMotion::Magazine::tracks) return false;
    const auto local = localOf(weapon); if (local == akimboLocal) return false;
    auto scene = a->Get3D(false); if (!scene) return false;
    RE::NiNode* model = nullptr;
    if (const auto& biped = a->GetBiped(false); biped)
        for (auto i = static_cast<int>(RE::BIPED_OBJECTS::kHandToHandMelee); i < static_cast<int>(RE::BIPED_OBJECTS::kTotal); ++i) {
            const auto& o = biped->objects[i];
            if (o.item == weapon && o.partClone && hazeWeaponVisuals::descends(o.partClone.get(), scene)) { model = o.partClone->AsNode(); break; }
        }
    if (!model) return false;
    const ModelSpec* spec = nullptr; const DropShape* shape = nullptr; bool pack = false;
    const auto fits = [&](const ModelSpec& m) {
        for (std::size_t i = 0; i < m.count; ++i) { auto o = geometry(model, RE::BSFixedString(m.pieces[i].shape)); if (!matches(o, m.pieces[i]) || o->GetAppCulled() || !o->parent) return false; }
        return m.count > 0;
    };
    if (const auto* own = packSpec(weapon); own && fits(own->model)) { spec = &own->model; shape = &own->drop; pack = true; }
    else for (std::size_t i = 0; i < std::size(modelSpecs); ++i)
        if (local && modelSpecs[i].local == local && fits(modelSpecs[i])) { spec = &modelSpecs[i]; shape = &dropShapes[i]; break; }
    if (!spec || !shape || shape->piece >= spec->count) return false;
    auto donor = hazeWeaponVisuals::source(spec->donor);
    std::vector<hazeMagazineDrop::Part> dropped; RE::NiAVObject* boxPiece = nullptr;
    for (std::size_t i = 0; i < spec->count; ++i) {
        const auto& ps = spec->pieces[i]; auto original = geometry(model, RE::BSFixedString(ps.shape));
        const bool shown = local == 0x801 || (pack && !*ps.body && std::string_view(ps.mag) == std::string_view(ps.shape));
        auto src = shown ? original : (donor ? geometry(donor, RE::BSFixedString(ps.mag)) : nullptr);
        auto object = src ? src->Clone() : nullptr;
        RE::NiPointer<RE::NiAVObject> copy(object ? netimmerse_cast<RE::NiAVObject*>(object) : nullptr);
        if (!copy) return false;
        hazeWeaponVisuals::stripCollision(copy.get()); copy->name = "Haze_DroppedMagazine"; copy->SetAppCulled(false);
        dropped.push_back({std::move(copy), original->world});
        if (i == shape->piece) boxPiece = original;
    }
    if (!boxPiece) return false;
    if (hide) {   // hide the pieces (a body-sharing piece gets the donor's body without the magazine)
        NpcHidden h; h.model.reset(model); bool ok = true;
        for (std::size_t i = 0; i < spec->count && ok; ++i) {
            const auto& ps = spec->pieces[i]; auto original = geometry(model, RE::BSFixedString(ps.shape));
            if (!original || !original->parent) { ok = false; break; }
            if (*ps.body) {
                auto src = donor ? geometry(donor, RE::BSFixedString(ps.body)) : nullptr; auto object = src ? src->Clone() : nullptr;
                RE::NiPointer<RE::NiAVObject> body(object ? netimmerse_cast<RE::NiAVObject*>(object) : nullptr);
                if (!body) { ok = false; break; }
                hazeWeaponVisuals::stripCollision(body.get()); body->name = "HazeMagazineBody"; body->SetAppCulled(false); body->local = original->local;
                h.bodies.push_back(std::move(body));
            }
            h.originals.emplace_back(original);
        }
        if (ok) {
            RE::NiUpdateData update{};
            for (std::size_t i = 0, b = 0; i < spec->count; ++i) if (*spec->pieces[i].body) {
                auto parent = h.originals[i]->parent; parent->AttachChild(h.bodies[b].get(), true); h.bodies[b]->Update(update); ++b;
            }
            h.reapply(); *hide = std::move(h);
        }
    }
    const auto& world = boxPiece->world;
    const auto at = [&](const float v[3], bool position) {
        const hazeMagazineDrop::V3 l{v[0], v[1], v[2]};
        auto turned = hazeMagazineDrop::apply(world.rotate, position ? l * world.scale : l);
        return position ? turned + hazeMagazineDrop::point(world.translate) : hazeMagazineDrop::unit(turned);
    };
    hazeMagazineDrop::Box box;
    box.center = at(shape->center, true); box.longAxis = at(shape->longAxis, false); box.thinAxis = at(shape->thinAxis, false);
    box.halfLong = shape->halfLong * world.scale; box.halfMid = shape->halfMid * world.scale; box.halfThin = shape->halfThin * world.scale;
    return hazeMagazineDrop::npcDisplay.spawn(player, std::move(dropped), box, 1, config, nullptr, a);
}
}
