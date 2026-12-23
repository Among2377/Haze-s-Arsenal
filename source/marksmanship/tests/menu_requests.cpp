#include "../src/MenuRequestPolicy.h"
#include <cstdlib>
#include <iostream>
#include <limits>
static unsigned checks = 0;
static void check(bool ok, const char* message) { ++checks; if (!ok) { std::cerr << message << '\n'; std::exit(1); } }
int main() {
    using Policy = haze::marksmanship::MenuRequestPolicy;
    Policy p;
    check(!p.active(), "starts idle");
    check(!p.request(true) && !p.active(), "an open StatsMenu cannot queue another entry");
    check(p.request(false) && p.requested(), "ordinary request accepted");
    check(p.request(false), "duplicate request coalesced");
    const auto token = p.queue();
    check(token && p.awaiting(), "one queued dispatch");
    check(!p.queue(), "a queued request cannot schedule a second task");
    check(p.request(false) && !p.queue(), "duplicate while queued stays one task");
    check(!p.dispatch(*token + 1, 0), "wrong ticket cannot dispatch");
    check(p.dispatch(*token, 0), "queued request claims before external call");
    check(!p.dispatch(*token, 0), "external reentrance cannot claim twice");
    check(p.observe(false, 4.9) == Policy::Observation::none, "bounded observation waits");
    check(p.observe(true, 4.9) == Policy::Observation::opened && !p.active(), "opening event ends observation");
    check(p.request(false), "subsequent entry accepted");
    const auto cancelled = p.queue(); p.reset();
    check(cancelled && !p.dispatch(*cancelled, 7), "load or reset invalidates queued work");
    check(p.request(false), "entry after load accepted");
    const auto fresh = p.queue();
    p.cancel(*cancelled);
    check(fresh && p.queued(*fresh), "stale cancellation cannot clear fresh request");
    p.cancel(*fresh);
    check(!p.active(), "final UI guard can cancel without retry");
    check(p.request(false), "external global join starts from request");
    p.joinExisting(10);
    check(!p.queue() && p.awaiting(), "pending Denji global is observed without another dispatch");
    check(p.observe(false, 14.9) == Policy::Observation::none, "external join observation bounded");
    check(p.observe(false, 15) == Policy::Observation::unobserved && !p.active(), "unobserved result ends without auto reopen");
    check(p.observe(true, 16) == Policy::Observation::none, "late external opening never issues a new request");
    check(p.request(false), "another explicit request allowed");
    const auto badTime = p.queue();
    check(badTime && !p.dispatch(*badTime, std::numeric_limits<double>::quiet_NaN()), "nonfinite observer clock rejected");
    p.cancel(*badTime);
    check(!p.active(), "failed dispatch cancelled explicitly");
    std::cout << "PASS: " << checks << " menu request lifecycle checks\n";
}
