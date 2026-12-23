#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "MuzzleAnchor.h"
#include "WeaponRegistry.h"
#include "MinHook.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>

namespace hazeMuzzleFx {
using Flash = RE::HighProcessData::MuzzleFlash;
using TransformFn = void (*)(Flash*, RE::TESObjectREFR*);
inline TransformFn originalTransform = nullptr;
inline std::array<RE::BGSProjectile*, 14> ownedProjectiles{};
inline bool installed = false;
// the held instance's muzzle_flash multiplier (part / look effect; set by the plugin, 1 = none set).
inline float (*flashScale)(RE::TESObjectWEAP*) = nullptr;
// one flash's look - a roll around the shot axis (+Y) and a size jitter, fixed for that flash (keyed by its clone).
struct Look { const void* key = nullptr; RE::NiMatrix3 roll{}; float jitter = 1.f; };
inline std::array<Look, 2> looks{};   // (1): two flashes at once (akimbo) keep their own roll
inline std::size_t lookNext = 0;
inline const Look& lookOf(const void* key) {
    for (const auto& l : looks) if (l.key == key) return l;
    auto& look = looks[lookNext]; lookNext = (lookNext + 1) % looks.size();
    {
        static std::uint32_t s = 0x9E3779B9u;
        auto next = [] () { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; };
        const float a = static_cast<float>(next() % 3600u) * (6.2831853f / 3600.f);
        const float c = std::cos(a), sn = std::sin(a);
        RE::NiMatrix3 r;
        r.entry[0][0] = c;   r.entry[0][1] = 0.f; r.entry[0][2] = sn;
        r.entry[1][0] = 0.f; r.entry[1][1] = 1.f; r.entry[1][2] = 0.f;
        r.entry[2][0] = -sn; r.entry[2][1] = 0.f; r.entry[2][2] = c;
        look.key = key; look.roll = r; look.jitter = .88f + static_cast<float>(next() % 1000u) * .00024f;
    }
    return look;
}
inline float scaleOf(Flash* flash) {
    const float s = flashScale ? flashScale(flash->weaponSource) : 1.f;
    return (std::isfinite(s) ? std::clamp(s, .1f, 4.f) : 1.f) * lookOf(flash->projectile3D.get()).jitter;   // (1): at least 0.1
}

#ifdef HAZE_BUILD_SE1597
inline constexpr std::uint64_t transformID = 42883;
#else
inline constexpr std::uint64_t transformID = 44060;
#endif

#if defined(HAZE_BUILD_SE1597) || defined(HAZE_BUILD_AE17104)
inline constexpr std::array<std::uint8_t, 34> signature{
    0x48,0x89,0x5C,0x24,0x18,0x48,0x89,0x7C,0x24,0x20,0x55,0x48,0x8D,0x6C,0x24,0xE0,0x48,
    0x81,0xEC,0x20,0x01,0x00,0x00,0x48,0x83,0x79,0x10,0x00,0x48,0x8B,0xFA,0x48,0x8B,0xD9};
#else
inline constexpr std::array<std::uint8_t, 34> signature{
    0x48,0x89,0x5C,0x24,0x18,0x57,0x48,0x81,0xEC,0x20,0x01,0x00,0x00,0x48,0x83,0x79,0x10,
    0x00,0x48,0x8B,0xFA,0x48,0x8B,0xD9,0x0F,0x84,0xBA,0x03,0x00,0x00,0x48,0x85,0xD2,0x0F};
#endif

inline void moveFlash(Flash* flash, RE::TESObjectREFR* shooter) {
    const auto actor = RE::PlayerCharacter::GetSingleton();
    if (!actor || shooter != actor || !flash || !flash->weaponSource || !flash->baseProjectile ||
        !flash->projectile3D || !flash->projectileNode ||
        std::ranges::find(ownedProjectiles, flash->baseProjectile) == ownedProjectiles.end()) {
        originalTransform(flash, shooter);
        return;
    }

    const auto main = RE::Main::GetSingleton();
    if (!main || main->threadID != GetCurrentThreadId() || !hazeRegistry::slotOf(flash->weaponSource)) {
        originalTransform(flash, shooter);
        return;
    }
    auto marker = hazeMuzzle::flashNode(actor, flash->weaponSource);
    if (!marker || marker->parent) {
        // no relocation, still the instance's size and the per-flash roll (the anchor's world, restored after).
        auto node = flash->projectileNode.get();
        const RE::NiTransform saved = node->world;
        node->world.rotate = saved.rotate * lookOf(flash->projectile3D.get()).roll;
        node->world.scale = saved.scale * scaleOf(flash);
        originalTransform(flash, shooter);
        node->world = saved;
        return;
    }

    // Verified in both runtimes: the engine updater reads only the effect clone
    // and the anchor's world transform, and does not retain the Flash argument.
    // Keep the original process-owned state and FX orientation intact.
    Flash placed{};
    placed.projectile3D = flash->projectile3D;
    placed.projectileNode.reset(marker);
    struct RestoreWorld {
        RE::NiNode* marker;
        RE::NiTransform world;
        ~RestoreWorld() { marker->world = world; }
    } restore{marker, marker->world};
    marker->world.rotate = flash->projectileNode->world.rotate * lookOf(flash->projectile3D.get()).roll;   // per-flash roll
    marker->world.scale = flash->projectileNode->world.scale * scaleOf(flash);                           // muzzle_flash x jitter
    originalTransform(&placed, shooter);
}

// NPC gun AI shots are launched directly (no engine weapon fire, so
// no engine flash). The shot's projectile muzzle flash model plays as a temporary effect at the shot origin (the muzzle when
// found), along the aim, with a random roll; its life is the projectile's flash duration (.05-.3 s). No light.
inline int npcFlashBudget = 4;   // flashes left in this 50 ms window (main thread; NPC gun AI update = 50 ms)
inline std::chrono::steady_clock::time_point npcFlashWindow{};
inline void npcFlash(RE::Actor* actor, RE::BGSProjectile* projectile, const RE::NiPoint3& at, float pitch, float yaw) {
    if (!actor || !projectile) return;
    const char* model = projectile->muzzleFlashModel.GetModel();
    const auto cell = actor->GetParentCell();
    if (!model || !*model || !cell || !std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z)) return;
    // no flash past 6000 units from the player, at most 4 per NPC gun AI update.
    const auto player = RE::PlayerCharacter::GetSingleton();
    if (!player || player->GetPosition().GetSquaredDistance(at) > 6000.f * 6000.f) return;
    {
        const auto now = std::chrono::steady_clock::now();
        if (now - npcFlashWindow > std::chrono::milliseconds(50)) { npcFlashWindow = now; npcFlashBudget = 4; }
        if (npcFlashBudget <= 0) return;
        --npcFlashBudget;
    }
    const float cp = std::cos(pitch), sp = std::sin(pitch), cy = std::cos(yaw), sy = std::sin(yaw);
    const RE::NiPoint3 f{sy * cp, cy * cp, -sp};                       // Skyrim: pitch positive down, yaw 0 = +Y
    RE::NiPoint3 r{f.y, -f.x, 0.f};                                     // f x up
    const float rl = std::sqrt(r.x * r.x + r.y * r.y);
    if (rl < 1e-4f) r = {1.f, 0.f, 0.f}; else { r.x /= rl; r.y /= rl; }
    const RE::NiPoint3 u{r.y * f.z - r.z * f.y, r.z * f.x - r.x * f.z, r.x * f.y - r.y * f.x};   // r x f
    static std::uint32_t s = 0x2545F491u;
    s ^= s << 13; s ^= s >> 17; s ^= s << 5;
    const float a = static_cast<float>(s % 3600u) * (6.2831853f / 3600.f), ca = std::cos(a), sa = std::sin(a);
    const RE::NiPoint3 x{r.x * ca + u.x * sa, r.y * ca + u.y * sa, r.z * ca + u.z * sa};       // roll around the shot axis
    const RE::NiPoint3 z{u.x * ca - r.x * sa, u.y * ca - r.y * sa, u.z * ca - r.z * sa};
    RE::NiMatrix3 m;   // columns = the flash model's X (right), Y (shot axis), Z (up) in the world
    m.entry[0][0] = x.x; m.entry[0][1] = f.x; m.entry[0][2] = z.x;
    m.entry[1][0] = x.y; m.entry[1][1] = f.y; m.entry[1][2] = z.y;
    m.entry[2][0] = x.z; m.entry[2][1] = f.z; m.entry[2][2] = z.z;
    const float life = std::clamp(std::isfinite(projectile->data.muzzleFlashDuration) ? projectile->data.muzzleFlashDuration : .1f, .05f, .3f);
    const auto fx = RE::BSTempEffectParticle::Spawn(cell, life, model, m, at, actor->GetScale(), 7, nullptr);
    static unsigned logs = 0;
    if (hazeDiagOn() && logs < 12) {
        ++logs;
        HAZE_DIAG_INFO("Haze NPC muzzle flash actor={:08X} model={} life={:.2f} spawned={}", actor->GetFormID(), model, life, fx != nullptr);
    }
}

// Install after the DataLoaded registry and resolver initialization. The array
// is populated before the detour is active and is immutable afterwards.
inline bool init() {
    if (installed)
        return true;
    const auto handler = RE::TESDataHandler::GetSingleton();
    if (!handler)
        return false;
    for (std::uint32_t i = 0; i < 12; ++i)
        ownedProjectiles[i] = handler->LookupForm<RE::BGSProjectile>(0x2830 + i, "Haze_Arsenal.esp");
    for (std::uint32_t i = 0; i < 2; ++i)
        ownedProjectiles[12 + i] = handler->LookupForm<RE::BGSProjectile>(0x3342 + i, "Haze_Arsenal.esp");
    if (!std::ranges::all_of(ownedProjectiles, [](auto projectile) { return projectile != nullptr; })) {
        SKSE::log::warn("Haze muzzle flash position disabled: Haze projectile records are incomplete");
        return false;
    }

    REL::Relocation<std::uintptr_t> entry{REL::ID(transformID)};
    auto address = reinterpret_cast<void*>(entry.address());
    if (std::memcmp(address, signature.data(), signature.size()) != 0) {
        SKSE::log::warn("Haze muzzle flash position disabled: transform signature changed (ID={})", transformID);
        return false;
    }
    auto status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED)
        return false;
    status = MH_CreateHook(address, reinterpret_cast<void*>(&moveFlash), reinterpret_cast<void**>(&originalTransform));
    if (status == MH_OK) {
        status = MH_EnableHook(address);
        if (status != MH_OK) {
            MH_RemoveHook(address);
            originalTransform = nullptr;
        }
    }
    if (status != MH_OK) {
        SKSE::log::warn("Haze muzzle flash position disabled: transform hook status={}", static_cast<int>(status));
        return false;
    }
    installed = true;
    SKSE::log::info("Haze muzzle flash transform installed (ID={})", transformID);
    return true;
}
}
