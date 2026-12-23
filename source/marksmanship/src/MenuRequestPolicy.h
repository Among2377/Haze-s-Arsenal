#pragma once
#include <cmath>
#include <cstdint>
#include <optional>

namespace haze::marksmanship {
// A request, a queued main-thread dispatch, and an observed menu are distinct.
// Own no UI objects here. The integration lock protects this finite mailbox.
class MenuRequestPolicy {
public:
    enum class State { idle, requested, queued, awaiting };
    enum class Observation { none, opened, unobserved };
private:
    State state_ = State::idle;
    std::uint64_t ticket_ = 0;
    double deadline_ = 0;
public:
    State state() const { return state_; }
    bool active() const { return state_ != State::idle; }
    bool requested() const { return state_ == State::requested; }
    bool awaiting() const { return state_ == State::queued || state_ == State::awaiting; }
    void reset() { ++ticket_; state_ = State::idle; deadline_ = 0; }
    bool request(bool alreadyOpen) {
        if (alreadyOpen) return false;
        if (state_ == State::idle) { ++ticket_; state_ = State::requested; }
        return true; // Coalesce accepted duplicate requests, never queue twice.
    }
    std::optional<std::uint64_t> queue() {
        if (state_ != State::requested) return {};
        state_ = State::queued;
        return ticket_;
    }
    bool queued(std::uint64_t ticket) const { return ticket == ticket_ && state_ == State::queued; }
    bool dispatch(std::uint64_t ticket, double now) {
        if (!queued(ticket) || !std::isfinite(now)) return false;
        state_ = State::awaiting;
        deadline_ = now + 5;
        return true;
    }
    void cancel(std::uint64_t ticket) { if (ticket == ticket_) reset(); }
    void joinExisting(double now) {
        if (!active() || !std::isfinite(now)) return;
        state_ = State::awaiting;
        deadline_ = now + 5;
    }
    Observation observe(bool open, double now) {
        if (!active()) return Observation::none;
        if (open) { reset(); return Observation::opened; }
        if (state_ == State::awaiting && std::isfinite(now) && now >= deadline_) {
            reset(); return Observation::unobserved;
        }
        return Observation::none;
    }
};
}
