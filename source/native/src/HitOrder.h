#pragma once
// (Riverwood inn shotgun CTD): Haze firearm hits are handed to the rest of the hit chain one at a time.
// 02:45:38 DoubleFreeWatch blocked a double free: two job threads, 4 ms apart, both inside the hit chain below the
// Haze hit hook (ChocolatePoise -> engine free) for pellets of one shell on the same NPC; 4 s later Acheron crashed reading that
// NPC's faction list. Eight pellets make simultaneous hits on one actor common, and mods in the chain are not safe for that.
// The gate is recursive (a hit inside a hit on the same thread passes) and timed: after `wait` the hit goes on unordered, as
// before, so a chain that waits on another thread can never freeze the game.
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>

namespace hazeHitOrder {
struct Stats {
    std::uint64_t entered = 0, waited = 0, timedOut = 0, maxWaitUs = 0;
};

class Gate {
public:
    explicit Gate(std::chrono::microseconds wait) : wait_(wait) {}
    class Hold {
    public:
        Hold(Gate& g) : gate_(&g) {
            gate_->entered_.fetch_add(1, std::memory_order_relaxed);
            if (gate_->m_.try_lock()) { owned_ = true; return; }
            const auto start = std::chrono::steady_clock::now();
            owned_ = gate_->m_.try_lock_for(gate_->wait_);
            const auto us = static_cast<std::uint64_t>(
                std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - start).count());
            waitedUs_ = us;
            gate_->waited_.fetch_add(1, std::memory_order_relaxed);
            if (!owned_) gate_->timedOut_.fetch_add(1, std::memory_order_relaxed);
            auto seen = gate_->maxWaitUs_.load(std::memory_order_relaxed);
            while (us > seen && !gate_->maxWaitUs_.compare_exchange_weak(seen, us, std::memory_order_relaxed)) {}
        }
        ~Hold() { if (owned_) gate_->m_.unlock(); }
        Hold(const Hold&) = delete;
        Hold& operator=(const Hold&) = delete;
        [[nodiscard]] bool ordered() const { return owned_; }
        [[nodiscard]] bool waited() const { return waitedUs_ != ~0ull; }
        [[nodiscard]] std::uint64_t waitedUs() const { return waitedUs_ == ~0ull ? 0 : waitedUs_; }
    private:
        Gate* gate_;
        bool owned_ = false;
        std::uint64_t waitedUs_ = ~0ull;
    };
    [[nodiscard]] Stats stats() const {
        return {entered_.load(std::memory_order_relaxed), waited_.load(std::memory_order_relaxed),
                timedOut_.load(std::memory_order_relaxed), maxWaitUs_.load(std::memory_order_relaxed)};
    }
private:
    std::recursive_timed_mutex m_;
    std::chrono::microseconds wait_;
    std::atomic<std::uint64_t> entered_{0}, waited_{0}, timedOut_{0}, maxWaitUs_{0};
};
}
