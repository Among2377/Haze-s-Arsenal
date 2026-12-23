#pragma once
#include <atomic>
#include <cstdint>
#include "ShotgunLaunchPolicy.h"

// the one player shot in flight, prepared on
// the main thread before the shot can fire. Launch-time consumers (shotgun launch gate, rounds-after-shot for perks) read
// this snapshot instead of Plugin state, so a shot fired on the Papyrus VM thread (fallback bridge: AuthorizeShot then
// Weapon.Fire at once) sees the same transaction as the main thread's later accounting. Single writer (main thread)
// publishes/retires with a sequence lock; the token is "claimed" by the VM's AuthorizeShot or the native commit.
// Pure: no game calls (tests/shot_transaction.cpp).
namespace ufg {
struct ShotSnapshot {
    std::uint32_t token = 0, weapon = 0, ammo = 0;
    std::uint64_t session = 0;
    bool ready = false;        // session ready and the shot valid when it was prepared
    int loadedAfter = -1;      // magazine rounds once this shot is authorized (Magazine::authorize decrements by one)
    bool claimed = false;      // AuthorizeShot (VM) or the native commit accepted this token
    bool left = false;         // Akimbo firing hand, owned by this same token/session
};
class ShotTransaction {
    std::atomic<std::uint64_t> seq{0};
    std::atomic<std::uint32_t> token{0}, weapon{0}, ammo{0}, claimedToken{0};
    std::atomic<std::uint64_t> session{0};
    std::atomic<bool> ready{false},left{false};
    std::atomic<int> loadedAfter{-1};
    void write(const ShotSnapshot& s) {
        seq.fetch_add(1, std::memory_order_acq_rel);          // odd: writing
        token.store(s.token, std::memory_order_relaxed); weapon.store(s.weapon, std::memory_order_relaxed);
        ammo.store(s.ammo, std::memory_order_relaxed); session.store(s.session, std::memory_order_relaxed);
        ready.store(s.ready, std::memory_order_relaxed); left.store(s.left,std::memory_order_relaxed); loadedAfter.store(s.loadedAfter, std::memory_order_relaxed);
        seq.fetch_add(1, std::memory_order_release);          // even: complete
    }
public:
    // Main thread only.
    void publish(ShotSnapshot s) { s.claimed = false; claimedToken.store(0, std::memory_order_relaxed); write(s); }
    void retire(std::uint32_t t) { if (t && token.load(std::memory_order_relaxed) == t) clear(); }
    void clear() { claimedToken.store(0, std::memory_order_relaxed); write({}); }
    // Any thread: the VM right after its handshake claim, or the main thread's native commit.
    void markClaimed(std::uint32_t t) { if (t) claimedToken.store(t, std::memory_order_release); }
    // Any thread: a consistent copy of the published shot, or an empty one.
    ShotSnapshot read() const {
        for (int attempt = 0; attempt < 64; ++attempt) {
            const auto s1 = seq.load(std::memory_order_acquire);
            if (s1 & 1) continue;
            ShotSnapshot r{token.load(std::memory_order_relaxed), weapon.load(std::memory_order_relaxed), ammo.load(std::memory_order_relaxed),
                           session.load(std::memory_order_relaxed), ready.load(std::memory_order_relaxed), loadedAfter.load(std::memory_order_relaxed), false,left.load(std::memory_order_relaxed)};
            std::atomic_thread_fence(std::memory_order_acquire);
            if (seq.load(std::memory_order_relaxed) != s1) continue;
            r.claimed = r.token && claimedToken.load(std::memory_order_acquire) == r.token;
            return r;
        }
        return {};
    }
};
// a transaction is only valid in the firing session it was prepared in. currentSession is
// the published active session (Plugin sessionPub: fireSession while a session runs, 0 otherwise), so a snapshot that
// survived a PreLoadGame/new game/revert boundary never counts as current, even if it was not cleared yet.
inline bool currentTransaction(const ShotSnapshot& s, std::uint64_t currentSession) noexcept {
    return s.token && s.claimed && currentSession && s.session == currentSession;
}
// The shotgun launch gate, from the transaction only (same rule as playerLaunchAllowed with the shot authorized).
inline bool launchEligible(const ShotSnapshot& s, std::uint64_t currentSession, std::uint32_t fired, std::uint32_t round, const ShotReceipt& receipt) noexcept {
    return currentTransaction(s, currentSession) && hazeShotgun::playerLaunchAllowed(s.ready, true, s.token, true, s.weapon, s.ammo, fired, round, receipt);
}
// Rounds left after the shot being launched, or -1 when no claimed shot of the current session is in flight.
inline int roundsAfterLaunch(const ShotSnapshot& s, std::uint64_t currentSession) noexcept { return currentTransaction(s, currentSession) ? s.loadedAfter : -1; }
}
