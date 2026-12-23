#pragma once
#include <atomic>
#include <cstdint>

// B1: the Papyrus fallback shot is checked on the main thread before it is dispatched.
// The VM's UFGN_API.AuthorizeShot only claims the armed token; the main thread later turns a claim into
// Magazine::authorize, or revokes an unclaimed token when the shot became invalid. Lock-free, so the VM thread never
// waits on Plugin state. Pure: no game calls (tests/shot_handshake.cpp).
namespace ufg {
class ShotHandshake {
    static constexpr std::uint64_t claimedBit = std::uint64_t{1} << 32;
    std::atomic<std::uint64_t> state{0};   // 0 = idle, token = armed, token|claimedBit = claimed by the VM
public:
    enum class Settle { idle, waiting, commit, revoked, stale };
    void arm(std::uint32_t token) { state.store(token); }
    void clear() { state.store(0); }
    // VM thread. True once, for the armed token only.
    bool claim(std::uint32_t token) {
        std::uint64_t expected = token;
        return token != 0 && state.compare_exchange_strong(expected, expected | claimedBit);
    }
    // Main thread. pending/authorized = the magazine's current shot; allowed = the shot checks still pass;
    // final = the completion arrived (an unclaimed token can no longer be claimed meaningfully).
    //  commit  -> call Magazine::authorize(token)      revoked -> call Magazine::invalidateUnstarted()
    //  waiting -> keep the token armed                 stale/idle -> nothing to do
    // allowed() is only evaluated while an unclaimed token is armed (the shot checks are not free).
    template <class Allowed> Settle settle(std::uint32_t pending, bool authorized, Allowed allowed, bool final, std::uint32_t& token) {
        for (;;) {
            auto v = state.load();
            if (!v) return Settle::idle;
            token = static_cast<std::uint32_t>(v);
            const bool current = token == pending && !authorized;
            if (v & claimedBit) {
                state.compare_exchange_strong(v, 0);
                return current ? Settle::commit : Settle::stale;
            }
            if (!final && current && allowed()) return Settle::waiting;
            if (state.compare_exchange_strong(v, 0)) return current ? Settle::revoked : Settle::stale;
            // The VM claimed it between the load and the revoke: settle the claim.
        }
    }
};
}
