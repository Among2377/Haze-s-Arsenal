#pragma once

#include <cstdint>

namespace hazeMagazineVisual {
// Animation markers of one reload (0.99.9):
//   out   the magazine leaves the gun (it is dropped)
//   hand  a fresh magazine appears in the support hand (clips whose hand takes part; never for Akimbo)
//   in    the magazine is seated in the gun again
enum class Mark : std::uint8_t { out, hand, in };
// One visual sequence per reload. Animation markers never change the gameplay magazine.
struct Sequence {
    std::uint64_t generation = 0;
    bool out = false;
    bool hand = false;
    std::uint8_t handPose = 0;   // 0 = the pose captured when the magazine left the gun; N = table row (first person)
    std::uint64_t drops = 0;   // counts accepted "out" markers; the display drops one magazine per count

    // countDrop=false: the magazine of this hand is already out (a reload resumed after a cancel); nothing falls again.
    void mark(std::uint64_t current, Mark event, std::uint8_t pose = 0, bool countDrop = true) {
        if (generation != current) {
            generation = current;
            out = event == Mark::out;
            hand = false;
            handPose = 0;
            if (out && countDrop) ++drops;
            return;
        }
        if (event == Mark::in) {
            out = hand = false;
        } else if (event == Mark::hand) {
            if (out && !hand) { hand = true; handPose = pose; }
        }
        // A second "out" inside the same reload is ignored: one sequence per reload.
    }
    void mark(std::uint64_t current, bool detach) { mark(current, detach ? Mark::out : Mark::in); }

    [[nodiscard]] bool detached(std::uint64_t current, bool reloading) const {
        return generation == current && out && reloading;
    }
    [[nodiscard]] bool inHand(std::uint64_t current, bool reloading) const {
        return detached(current, reloading) && hand;
    }
};
// step 4: which hand's magazine is out of the drawn gun (0 = right / single gun, 1 = Akimbo left).
// Not saved. Kept per owner (session, weapon, instance); any other owner or a holstered gun clears it.
struct OutOwner {
    std::uint64_t session = 0; std::uint32_t weapon = 0, instance = 0;
    bool operator==(const OutOwner&) const = default;
};
struct OutState {
    OutOwner owner{}; std::uint8_t hands = 0;
    void sync(const OutOwner& current, bool drawn) { if (!drawn || !(current == owner) || !current.weapon) { owner = current; hands = 0; } }
    void set(const OutOwner& current, unsigned hand) { if (!(current == owner)) { owner = current; hands = 0; } if (hand < 2 && current.weapon) hands |= 1u << hand; }
    void clear(const OutOwner& current, unsigned hand) { if (current == owner && hand < 2) hands &= ~(1u << hand); }
    [[nodiscard]] bool out(const OutOwner& current, unsigned hand) const { return hand < 2 && current == owner && current.weapon && ((hands >> hand) & 1u); }
    [[nodiscard]] bool any() const { return hands != 0; }
};
}
