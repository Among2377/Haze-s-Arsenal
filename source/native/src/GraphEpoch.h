#pragma once
#include <atomic>
#include <cstdint>

// a graph event deferred from an animation job to the main thread keeps the reload/cycle
// action ("generation") it was received in. The main thread bumps the generation for every reload/cycle start, cancel,
// interrupt and load, and publishes it to an atomic mirror the event thread can read. A deferred event is handled only
// if its action is still the current one. Pure (tests/graph_epoch.cpp).
namespace hazeGraphEpoch {
inline constexpr bool current(std::uint64_t received, std::uint64_t now) noexcept { return received == now; }
// the same rule for the firing session an off-main equip event was received in
// (Plugin sessionPub at receipt vs. the current session when the main thread handles it).
inline constexpr bool sessionCurrent(std::uint64_t receivedSession, std::uint64_t currentSession) noexcept { return receivedSession == currentSession; }
// The same publish/read pattern as Plugin's generation + generationPub (State.inl bumpGeneration), for tests.
struct Mirror {
    std::uint64_t generation = 0;                 // main thread
    std::atomic<std::uint64_t> published{0};      // any thread
    void bump() { ++generation; published.store(generation, std::memory_order_release); }
    std::uint64_t receive() const { return published.load(std::memory_order_acquire); }
};
}
