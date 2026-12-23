#pragma once
namespace ufg {
// Presentation flags only. Shotgun head notices remain subordinate to the
// global head switch; critical notices are independent of both head switches.
constexpr unsigned combatNoticeFlags(unsigned mask, bool head, bool critical,
                                     bool shotgunImpact) noexcept {
    return ((head && (mask & 1u) && (!shotgunImpact || (mask & 4u))) ? 1u : 0u) |
           ((critical && (mask & 2u)) ? 2u : 0u);
}
}
