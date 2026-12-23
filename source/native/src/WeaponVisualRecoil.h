#pragma once
#include "VisualRecoilPolicy.h"
#include "AkimboPolicy.h"
#include "WeaponVisuals.h"
#include <array>
#include <chrono>
#include <numbers>

namespace hazeVisualRecoil {
// Only draw transforms of rigid mesh leaves are changed. The 3P weapon model
// root, muzzle/emitter nodes, joints, camera and collision stay engine-owned.
// Restore after ownership verification before the next original actor update.
inline Pulse pulse;
inline bool leftShot=false;
inline bool meshLeft=false;
inline bool onEngineThread() {
    const auto main = RE::Main::GetSingleton();
    return main && main->threadID == GetCurrentThreadId();
}
inline double now() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
struct Shape {
    RE::NiPointer<RE::NiAVObject> geometry;
    RE::NiTransform base, written;
    bool owned = false;
};
struct Mesh {
    static constexpr std::size_t maxShapes = 96;
    RE::NiPointer<RE::NiAVObject> root, rightHand, leftHand;
    std::array<Shape, maxShapes> shapes;
    std::size_t count = 0;
    int slot = -1;
    std::uint64_t revision = 0;
    Context context;
    bool collected = false;
};
inline Mesh mesh;

inline void refreshGeometry(RE::NiAVObject* geometry) {
    RE::NiUpdateData data{};
    data.flags.set(RE::NiUpdateData::Flag::kDisableCollision);
    geometry->UpdateWorldData(&data);
    geometry->UpdateWorldBound();
}
inline void restore() {
    for (std::size_t i = 0; i < mesh.count; ++i) {
        auto& shape = mesh.shapes[i];
        if (!shape.owned)
            continue;
        auto geometry = shape.geometry.get();
        if (geometry->local == shape.written) {
            geometry->local = shape.base;
            if (geometry->parent)
                refreshGeometry(geometry);
        }
        shape.owned = false;
    }
}
inline void clear() {
    restore();
    for (std::size_t i = 0; i < mesh.count; ++i)
        mesh.shapes[i].geometry.reset();
    mesh.count = 0;
    mesh.root.reset();
    mesh.rightHand.reset();
    mesh.leftHand.reset();
    mesh.slot = -1;
    mesh.context = {};
    mesh.collected = false;
}
inline void cancel() {
    clear();
    pulse = {};
}

inline bool rigidGeometry(RE::NiAVObject* object) {
    if (object->collisionObject || object->GetControllers())
        return false;
    if (auto shape = object->AsTriShape())
        return !shape->AsDynamicTriShape() && !shape->GetGeometryRuntimeData().skinInstance;
    if (auto shape = object->AsNiTriShape())
        return !shape->GetRuntimeData().spSkinInstance;
    return false;
}

inline bool collect(RE::NiAVObject* object, unsigned depth, unsigned& remaining) {
    if (!object)
        return true;
    if (!remaining || depth >= 24)
        return false;
    --remaining;
    if (auto node = object->AsNode()) {
        // Marker, light, and attached muzzle effect trees are engine-owned.
        const std::string_view name = node->name.c_str() ? node->name.c_str() : "";
        if (name == "ProjectileNode" || name == "MuzzleFlash" || name == "MuzzleFlashNode" ||
            name.starts_with("HazeMuzzle"))
            return true;
        for (const auto& child : node->GetChildren())
            if (!collect(child.get(), depth + 1, remaining))
                return false;
    } else if (rigidGeometry(object)) {
        if (mesh.count == mesh.shapes.size())
            return false;
        mesh.shapes[mesh.count++].geometry.reset(object);
    }
    return true;
}

inline bool acquire(RE::PlayerCharacter* player, RE::TESObjectWEAP* weapon, Context context) {
    const auto third = player->Get3D(false);
    const auto first = player->Get3D(true);
    const auto biped = player->GetBiped(false).get();
    if (!third || third == first || !biped)
        return false;

    if (meshLeft!=leftShot){clear();meshLeft=leftShot;}
    if (mesh.context != context)
        clear();
    if(leftShot&&hazeAkimbo::weapon(weapon->GetLocalFormID())){
        static const RE::BSFixedString effectName{"HazeAkimboLeftRoot"},leftHand{"NPC L Hand [LHnd]"};
        const auto effect=third->GetObjectByName(effectName);
        if(!effect||!effect->parent)return false;
        if(mesh.root&&mesh.root.get()!=effect)return false;
        mesh.root.reset(effect);mesh.rightHand.reset(third->GetObjectByName(leftHand));mesh.context=context;
        if(!mesh.collected){unsigned remaining=256;if(!collect(effect,0,remaining))return false;mesh.collected=true;}
        return mesh.rightHand!=nullptr;
    }
    const auto matching = [=](int i) {
        const auto& slot = biped->objects[i];
        return slot.item == weapon && slot.partClone &&
            hazeWeaponVisuals::descends(slot.partClone.get(), third) &&
            !hazeWeaponVisuals::descends(slot.partClone.get(), first);
    };
    if (mesh.root && (!matching(mesh.slot) || biped->objects[mesh.slot].partClone.get() != mesh.root.get()))
        return false;   // An in-flight pulse belongs to the old model only.
    if (!mesh.root) {
        for (int i = RE::BIPED_OBJECTS::kHandToHandMelee; i < RE::BIPED_OBJECTS::kQuiver; ++i) {
            if (!matching(i))
                continue;
            mesh.root = biped->objects[i].partClone;
            mesh.slot = i;
            break;
        }
        if (!mesh.root)
            return false;
        static const RE::BSFixedString right{"NPC R Hand [RHnd]"}, left{"NPC L Hand [LHnd]"};
        mesh.rightHand.reset(third->GetObjectByName(right));
        mesh.leftHand.reset(third->GetObjectByName(left));
        mesh.context = context;
    }
    if (!hazeWeaponVisuals::descends(mesh.rightHand.get(), third))
        return false;
    if (!mesh.collected || mesh.revision != hazeWeaponVisuals::seenState) {
        for (std::size_t i = 0; i < mesh.count; ++i)
            mesh.shapes[i].geometry.reset();
        mesh.count = 0;
        unsigned remaining = 256;
        if (!collect(mesh.root.get(), 0, remaining))
            return false;
        mesh.revision = hazeWeaponVisuals::seenState;
        mesh.collected = true;
    }
    return true;
}

inline bool finite(const RE::NiPoint3& point) {
    return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}
inline void apply(RE::PlayerCharacter* player, RE::TESObjectWEAP* weapon, Context context, bool twoHands) {
    const double time = now();
    if (!weapon || !pulse.matches(context, time)) {
        cancel();
        return;
    }
    const auto motion = pulse.motion(time);
    if (motion.degrees < 0.01f && motion.rearward < 0.01f && motion.rise < 0.01f)
        return;
    if (!acquire(player, weapon, context)) {
        cancel();
        return;
    }

    const auto forward = mesh.root->world.rotate.GetVectorY();
    // Gun local +Y points forward on the inspected Haze 3P weapon roots.
    // forward cross world up gives a side axis even while strafing/sneaking.
    auto axis = RE::NiPoint3{forward.y, -forward.x, 0};
    if (!finite(axis) || axis.Unitize() < 0.15f)
        return;
    auto pivot = mesh.rightHand->world.translate;
    if (twoHands && hazeWeaponVisuals::descends(mesh.leftHand.get(), player->Get3D(false))) {
        const auto between = mesh.leftHand->world.translate - pivot;
        if (between.SqrLength() < 70.f * 70.f)
            pivot += between * 0.40f;
    }
    if (!finite(pivot))
        return;
    const float angle = -motion.degrees * std::numbers::pi_v<float> / 180.0f; // NiMatrix3 uses clockwise positive.
    const auto shift = RE::NiPoint3{axis.y * motion.rearward, -axis.x * motion.rearward, motion.rise};
    for (std::size_t i = 0; i < mesh.count; ++i) {
        auto& shape = mesh.shapes[i];
        const auto geometry = shape.geometry.get();
        const auto parent = geometry->parent;
        if (!parent || geometry->GetAppCulled() || !hazeWeaponVisuals::descends(parent, mesh.root.get()))
            continue;
        const auto& world = parent->world;
        if (!std::isfinite(world.scale) || world.scale < 0.001f || !finite(world.translate))
            continue;
        const auto inverse = world.rotate.Transpose();
        const auto localAxis = inverse * axis;
        const auto localPivot = inverse * ((pivot - world.translate) / world.scale);
        const auto localShift = inverse * (shift / world.scale);
        if (!finite(localAxis) || !finite(localPivot) || !finite(localShift))
            continue;
        RE::NiMatrix3 kick;
        kick.MakeRotation(angle, localAxis);
        shape.base = geometry->local;
        shape.written = shape.base;
        shape.written.rotate = kick * shape.base.rotate;
        shape.written.translate = localPivot + kick * (shape.base.translate - localPivot) + localShift;
        geometry->local = shape.written;
        shape.owned = true;
        refreshGeometry(geometry);
    }
}
}
