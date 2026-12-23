#pragma once
#include <atomic>
#include <cstdint>

namespace ufg {
// One queued delivery for two notice kinds. Epoch, visibility and ownership stay in
// one CAS word so an old task cannot drain a newer session's pending notices.
class CombatNoticeMailbox {
    std::atomic<std::uint64_t> state_{16};
public:
    std::uint64_t put(unsigned flags) noexcept {
        flags &= 3;
        if (!flags) return 0;
        auto old = state_.load();
        for (;;) {
            if (!(old & 8)) return 0; // Hide and post eligibility share this CAS.
            const auto next = old | flags | 4;
            if (state_.compare_exchange_weak(old, next)) return (old & 4) ? 0 : (old >> 4);
        }
    }
    unsigned take(std::uint64_t token) noexcept {
        auto old = state_.load();
        while ((old >> 4) == token && (old & 4) && (old & 8)) {
            if (state_.compare_exchange_weak(old, (token << 4) | 8)) return static_cast<unsigned>(old & 3);
        }
        return 0;
    }
    std::uint64_t invalidate(bool hide = false) noexcept {
        auto old = state_.load();
        std::uint64_t next;
        do { next = (((old >> 4) + 1) << 4) | (hide ? 0 : (old & 8)); } while (!state_.compare_exchange_weak(old, next));
        return next >> 4;
    }
    void show() noexcept { state_.fetch_or(8); }
    bool current(std::uint64_t token) const noexcept { return (state_.load() >> 4) == token; }
};
}
