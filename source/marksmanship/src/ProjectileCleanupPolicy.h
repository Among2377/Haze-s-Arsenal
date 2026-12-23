#pragma once
#include <cmath>
#include <cstddef>
#include <unordered_map>

namespace haze::marksmanship {
// General missed-projectile maintenance is not a gameplay timer. Keep live or
// queued projectile handles regardless of age. Counter Blast still observes
// expired shell handles every update, so its cooldown marker is never delayed.
class ProjectileCleanup {
    double nextFull_ = 0;
public:
    static constexpr std::size_t threshold = 512;
    static constexpr double interval = .25;
    void reset() noexcept { nextFull_ = 0; }
    template<class Table, class Invalid>
    std::size_t run(Table& table, double now, bool counterPending, Invalid invalid) {
        const bool full = table.size() > threshold && std::isfinite(now) && now >= nextFull_;
        if (full) nextFull_ = now + interval; // no catch-up loop after a pause
        if (!full && !counterPending) return 0;
        return std::erase_if(table, [&](const auto& row) {
            return (full || row.second.shellHits) && invalid(row.second);
        });
    }
};
}
