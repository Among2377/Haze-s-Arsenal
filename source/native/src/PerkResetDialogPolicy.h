#pragma once
#include <atomic>
#include <cstdint>

namespace ufg {
// The private engine callback owns the result, never SkyUI's state number or
// its shared messageDialogClosed event. Positive tickets fit Papyrus Int.
class PerkResetDialogPolicy {
public:
    using Ticket = std::uint32_t;
    enum class Phase : std::uint8_t { idle, queued, shown, closedCancel, closedAccept, consumed, failed };
    enum class Failure : std::int32_t {
        noTasks = -1, noJournal = -2, otherMessage = -3,
        createRejected = -4, notDisplayed = -5, alreadyPending = -6
    };
    struct Cancellation { Ticket ticket; bool ownedDialog; };
    struct DisplayProof { bool open, populated, movie, ownedCurrent, openingAfterCreate; };
    static constexpr Ticket maximumTicket = 0x7fffffff;

    Ticket request() noexcept {
        auto old = state_.load();
        for (;;) {
            const auto p = phase(old);
            if (p == Phase::queued || p == Phase::shown || p == Phase::closedAccept)
                return 0; // A duplicate cannot replace a live confirmation.
            const auto t = ticket(old) == maximumTicket ? 1 : ticket(old) + 1;
            if (state_.compare_exchange_weak(old, pack(t, Phase::queued))) return t;
        }
    }
    Ticket currentTicket() const noexcept { return ticket(state_.load()); }
    bool is(Ticket token, Phase value) const noexcept { return state_.load() == pack(token, value); }
    bool isCurrent(Ticket token) const noexcept { return token && ticket(state_.load()) == token; }
    bool active(Ticket token) const noexcept {
        const auto value = state_.load();
        return token && ticket(value) == token && (phase(value) == Phase::queued || phase(value) == Phase::shown);
    }
    std::int32_t status(Ticket token) const noexcept {
        const auto value = state_.load();
        if (!token || ticket(value) != token) return 0;
        const auto code = static_cast<std::uint8_t>(value & 0xff);
        return code >= failureBase ? -(code - failureBase) : static_cast<std::int32_t>(phase(value));
    }
    bool markShown(Ticket token) noexcept {
        auto expected = pack(token, Phase::queued);
        return state_.compare_exchange_strong(expected, pack(token, Phase::shown));
    }
    bool observeDisplay(Ticket token, DisplayProof proof) noexcept {
        return proof.open && proof.populated && proof.movie && proof.ownedCurrent && proof.openingAfterCreate && markShown(token);
    }
    bool markFailed(Ticket token, Failure reason) noexcept {
        auto old = state_.load();
        while (token && ticket(old) == token && (phase(old) == Phase::queued || phase(old) == Phase::shown)) {
            const auto next = (static_cast<std::uint64_t>(token) << 8) |
                              (failureBase - static_cast<std::int32_t>(reason));
            if (state_.compare_exchange_weak(old, next)) return true;
        }
        return false;
    }
    bool shown() const noexcept {
        const auto p = phase(state_.load());
        return p == Phase::shown || p == Phase::closedAccept;
    }
    bool failed() const noexcept { return phase(state_.load()) == Phase::failed; }
    bool recordResult(Ticket token, bool accepted) noexcept {
        auto expected = pack(token, Phase::shown);
        return state_.compare_exchange_strong(expected, pack(token, accepted ? Phase::closedAccept : Phase::closedCancel));
    }
    bool resultReady(Ticket token, bool accepted) const noexcept { return is(token, accepted ? Phase::closedAccept : Phase::closedCancel); }
    bool consumeResult(Ticket token, bool accepted) noexcept {
        auto expected = pack(token, accepted ? Phase::closedAccept : Phase::closedCancel);
        return state_.compare_exchange_strong(expected, pack(token, Phase::consumed));
    }
    Cancellation cancel(Ticket token) noexcept {
        auto old = state_.load();
        while (token && ticket(old) == token) {
            const auto p = phase(old);
            if (p == Phase::consumed || p == Phase::failed || p == Phase::closedCancel)
                return {token, false};
            if (state_.compare_exchange_weak(old, pack(token, Phase::closedCancel)))
                return {token, p == Phase::queued || p == Phase::shown};
        }
        return {token, false};
    }
    Cancellation cancel() noexcept { return cancel(currentTicket()); }
private:
    static constexpr std::uint8_t failureBase = 16;
    static constexpr std::uint64_t pack(Ticket token, Phase p) noexcept { return (static_cast<std::uint64_t>(token) << 8) | static_cast<std::uint8_t>(p); }
    static constexpr Ticket ticket(std::uint64_t value) noexcept { return static_cast<Ticket>(value >> 8); }
    static constexpr Phase phase(std::uint64_t value) noexcept {
        const auto code = static_cast<std::uint8_t>(value & 0xff);
        return code >= failureBase ? Phase::failed : static_cast<Phase>(code);
    }
    std::atomic<std::uint64_t> state_{};
};
}
