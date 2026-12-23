#pragma once
#include "HudBridge.h"
#include "CombatNoticeMailbox.h"
#include "CombatNoticePolicy.h"
#include <SKSE/SKSE.h>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <format>

// Presentation only: hit classification/damage/critical success remain owned by
// their existing hit handlers. No new view, per-frame polling or per-hit log.
namespace hazeCombatNotices {
inline std::atomic_uint enabledMask{7}; // Head, critical, shotgun head enabled.
// Scoped by the synchronous projectile impact wrapper, restored on return.
// Never infer the hit weapon from the player's currently equipped weapon.
inline thread_local bool shotgunImpact = false;
inline ufg::CombatNoticeMailbox mailbox;
inline void invalidate() noexcept { mailbox.invalidate(true); }
inline void shown() noexcept { mailbox.show(); }
inline void init() { hud::onHidden = invalidate; hud::onShown = shown; if(hud::shown)mailbox.show(); }
inline void clear() {
    const auto token = mailbox.invalidate();
    if (auto tasks = SKSE::GetTaskInterface()) tasks->AddTask([token] {
        if (mailbox.current(token) && hud::api && hud::view && hud::domReady.load())
            hud::api->InteropCall(hud::view, "ufgCombatNoticeClear", "");
    });
}
inline void setEnabled(bool headshot, bool critical, bool shotgunHeadshot = true) {
    const unsigned mask = (headshot ? 1u : 0u) | (critical ? 2u : 0u) | (shotgunHeadshot ? 4u : 0u);
    if (enabledMask.exchange(mask) == mask) return;
    const auto token = mailbox.invalidate();
    if (auto tasks = SKSE::GetTaskInterface()) tasks->AddTask([token] {
        if (!mailbox.current(token) || !hud::api || !hud::view || !hud::domReady.load()) return;
        const auto latest = enabledMask.load();
        const auto data = std::format("{{\"headshot\":{},\"critical\":{}}}", (latest & 1) ? "true" : "false", (latest & 2) ? "true" : "false");
        hud::api->InteropCall(hud::view, "ufgCombatNoticeSettings", data.c_str());
    });
}
inline void post(bool headshot, bool critical, std::uint64_t hitKey = 0, bool shotgunHead = false) {
    const unsigned mask = enabledMask.load();
    const unsigned allowed = ufg::combatNoticeFlags(mask, headshot, critical, shotgunHead);
    headshot = (allowed & 1u) != 0; critical = (allowed & 2u) != 0;
    // ALD and deferred critical callbacks cannot always share a stable hit key.
    // Keep two fixed rows/deadlines, with no claim that they represent one hit.
    // Retain the optional interface argument for future correlation metadata.
    (void)hitKey;
    if (!headshot && !critical) return;
    auto tasks = SKSE::GetTaskInterface();
    if (!tasks) return;
    const auto token = mailbox.put((headshot ? 1u : 0u) | (critical ? 2u : 0u));
    if (!token) return; // Existing task will drain the OR-ed flags.
    const auto queuedAt = std::chrono::steady_clock::now();
    tasks->AddTask([token, queuedAt] {
        unsigned flags = mailbox.take(token);
        if (!flags || std::chrono::steady_clock::now() - queuedAt >= std::chrono::milliseconds(1600)) return;
        const unsigned latestMask = enabledMask.load();
        flags &= latestMask;
        // The collision/ALD callback never reads HUD globals or invokes Prisma.
        // Recheck visibility here, on the main thread, and drop hidden/unready hits.
        if (!flags || !mailbox.current(token) || !hud::available() || !hud::shown) return;
        const auto data = std::format("{{\"headshot\":{},\"critical\":{},\"headshotEnabled\":{},\"criticalEnabled\":{},\"ttl\":1600}}", (flags & 1) ? "true" : "false", (flags & 2) ? "true" : "false", (latestMask & 1) ? "true" : "false", (latestMask & 2) ? "true" : "false");
        hud::api->InteropCall(hud::view, "ufgCombatNotice", data.c_str());
    });
}
}
