// Haze firearm hits pass the rest of the hit chain one at a time (HitOrder.h).
#include "HitOrder.h"
#include <atomic>
#include <cassert>
#include <chrono>
#include <iostream>
#include <thread>
#include <vector>
using namespace std::chrono_literals;

int main() {
    // No contention: ordered, no wait recorded.
    {
        hazeHitOrder::Gate g{4ms};
        { hazeHitOrder::Gate::Hold h{g}; assert(h.ordered() && !h.waited()); }
        const auto s = g.stats();
        assert(s.entered == 1 && s.waited == 0 && s.timedOut == 0);
    }
    // A hit inside a hit on the same thread passes (recursive).
    {
        hazeHitOrder::Gate g{4ms};
        hazeHitOrder::Gate::Hold outer{g};
        hazeHitOrder::Gate::Hold inner{g};
        assert(outer.ordered() && inner.ordered() && !inner.waited());
    }
    // Eight pellets on eight threads: never two inside at once, every hit runs.
    {
        hazeHitOrder::Gate g{200ms};
        std::atomic_int inside{0}, peak{0}, done{0};
        std::vector<std::thread> pellets;
        for (int i = 0; i < 8; ++i) pellets.emplace_back([&] {
            hazeHitOrder::Gate::Hold h{g};
            assert(h.ordered());
            const int now = ++inside;
            int seen = peak.load();
            while (now > seen && !peak.compare_exchange_weak(seen, now)) {}
            std::this_thread::sleep_for(1ms);
            --inside; ++done;
        });
        for (auto& t : pellets) t.join();
        assert(peak.load() == 1 && done.load() == 8);
        const auto s = g.stats();
        assert(s.entered == 8 && s.timedOut == 0);
    }
    // A holder that never lets go: the next hit goes on unordered after the wait (no freeze) and is counted.
    {
        hazeHitOrder::Gate g{5ms};
        std::atomic_bool held{false}, release{false};
        std::thread stuck([&] { hazeHitOrder::Gate::Hold h{g}; held = true; while (!release) std::this_thread::sleep_for(1ms); });
        while (!held) std::this_thread::sleep_for(1ms);
        {
            hazeHitOrder::Gate::Hold h{g};
            assert(!h.ordered() && h.waited() && h.waitedUs() >= 4000);
        }
        release = true; stuck.join();
        const auto s = g.stats();
        assert(s.timedOut == 1 && s.waited == 1 && s.maxWaitUs >= 4000);
    }
    std::cout << "Hit order: uncontended, recursive, eight pellets one at a time, timed fallback\n";
}
