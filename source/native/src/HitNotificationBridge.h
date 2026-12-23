#pragma once
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <Windows.h>
#include <Psapi.h>
#include <intrin.h>
#include <atomic>
#include "MinHook.h"
#include "CombatNotices.h"
#include "NotificationRoutingPolicy.h"

// Presentation-only bridge. ALD rules/damage and its DLL/INI stay untouched.
// ALD's rule-success message predates final damage processing: this signal is
// a passed head rule, not independent proof of a positive final health loss.
namespace hazeHitNotifications {
using NotificationFn = void (*)(const char*, const char*, bool);
inline NotificationFn originalNotification = nullptr;
inline std::atomic_bool installed{false}, patchActive{false};
inline std::atomic_uintptr_t aldBase{0};
inline std::atomic_size_t aldBytes{0};

// Capture at the actual game API detour entry. Inlining this into another
// helper would change which return address is inspected for ALD provenance.
__declspec(noinline) inline void notification(const char* text, const char* sound, bool cancelQueued) {
    const auto caller = reinterpret_cast<std::uintptr_t>(_ReturnAddress());
    const bool active = patchActive.load(std::memory_order_acquire);
    const ufg::NotificationSourceRange source{aldBase.load(std::memory_order_relaxed),
                                              aldBytes.load(std::memory_order_relaxed)};
    if (ufg::routeALDHeadshotNotification(active, source, caller, text)) {
        // Bounded atomic mailbox + SKSE task only. Never acquire Main/skill/UI
        // locks, query modules, retain text, or invoke Prisma on this callback.
        hazeCombatNotices::post(true, false, 0, hazeCombatNotices::shotgunImpact);
        return;
    }
    originalNotification(text, sound, cancelQueued);
}

// Call once on DataLoaded, after optional plugins have loaded. Subsequent calls
// reuse the installed hook; there is no loader lookup in the notification path.
inline bool install() {
    if (installed.load(std::memory_order_acquire)) return true;
    auto data = RE::TESDataHandler::GetSingleton();
    auto patch = data ? data->LookupModByName("Haze_Arsenal_ALD.esp") : nullptr;
    auto module = GetModuleHandleW(L"ArcheryLocationalDamage.dll");
    MODULEINFO info{};
    if (!patch || patch->compileIndex == 0xFF || !module ||
        !K32GetModuleInformation(GetCurrentProcess(), module, &info, sizeof(info))) return false;
    const ufg::NotificationSourceRange source{reinterpret_cast<std::uintptr_t>(info.lpBaseOfDll), info.SizeOfImage};
    if (!source.valid()) return false;

    auto status = MH_Initialize();
    if (status != MH_OK && status != MH_ERROR_ALREADY_INITIALIZED) {
        SKSE::log::warn("Haze ALD head notification bridge unavailable: MinHook initialization {}", static_cast<int>(status));
        return false;
    }
    // Same void(const char*, const char*, bool) engine API on both targets.
    // The SE address and argument registers were checked against captured
    // Skyrim1.5.97 code (ID52050 -> RVA0x8DA3D0); never use the AE ID on SE.
    REL::Relocation<std::uintptr_t> entry{REL::ID(hazeRuntime::notificationID)};   // H6 address table (SE 52050 / AE 52933)
    auto target = reinterpret_cast<void*>(entry.address());
    status = MH_CreateHook(target, reinterpret_cast<void*>(&notification), reinterpret_cast<void**>(&originalNotification));
    if (status != MH_OK) {
        // A creation failure owns no hook. Never remove somebody else's one.
        SKSE::log::warn("Haze ALD head notification bridge unavailable: hook creation {}", static_cast<int>(status));
        return false;
    }
    aldBase.store(source.base, std::memory_order_relaxed);
    aldBytes.store(source.bytes, std::memory_order_relaxed);
    patchActive.store(true, std::memory_order_release);
    status = MH_EnableHook(target);
    if (status != MH_OK) {
        patchActive.store(false, std::memory_order_release);
        MH_RemoveHook(target); // Only the hook successfully created above.
        originalNotification = nullptr;
        SKSE::log::warn("Haze ALD head notification bridge unavailable: hook enable {}", static_cast<int>(status));
        return false;
    }
    installed.store(true, std::memory_order_release);
    SKSE::log::info("Haze ALD head notification bridge installed: cached caller range, exact known head messages only");
    return true;
}
}
