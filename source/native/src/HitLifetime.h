#pragma once
#include <cstdint>

// An engine hit may synchronously run death, script and nested-hit callbacks.
// Retain the actor resolved by HitData, rather than relying on the lifetime of
// the raw hook argument after the original engine handler returns. A lease
// never substitutes a different actor or re-tags work across a load boundary.
namespace hazeHitLifetime {
template<class Pointer> struct TargetLease {
    Pointer actor;
    std::uint32_t session;
    bool current(std::uint32_t now)const noexcept { return bool(actor)&&session==now; }
    explicit operator bool()const noexcept { return bool(actor); }
};

template<class Handle,class Actor>
auto pinTarget(const Handle& handle,Actor* expected,std::uint32_t session){
    auto actor=handle.get();
    if(!expected||actor.get()!=expected)actor=decltype(actor){};
    return TargetLease<decltype(actor)>{actor,session};
}
}
