#pragma once
#include <array>
#include <cstddef>

namespace hazeAmmoMaterialRepair {
enum class Event { restored, failed, unavailable };
struct Result {
    unsigned checked = 0;
    unsigned missing = 0;
    unsigned restored = 0;
    unsigned failed = 0;
    unsigned unavailable = 0;
};

// Called only at data/session startup for the canonical Haze ammunition arrays.
// Existing keywords, including keywords added by another mod, are retained.
// This has no projectile hook, polling loop, or per-shot work.
template <class Ammo, class Keyword, std::size_t N, class Observer>
Result ensure(const std::array<Ammo*, N>& standards,
              const std::array<Ammo*, N>& silvers,
              Keyword* standardKeyword, Keyword* silverKeyword,
              Observer observe)
{
    Result result;
    const auto one = [&](Ammo* ammo, Keyword* keyword, std::size_t caliber, bool silver) {
        if (!ammo || !keyword) {
            ++result.unavailable;
            observe(ammo, keyword, caliber, silver, Event::unavailable);
            return;
        }
        ++result.checked;
        if (ammo->HasKeyword(keyword)) {
            return;
        }
        ++result.missing;
        ammo->AddKeyword(keyword);
        if (ammo->HasKeyword(keyword)) {
            ++result.restored;
            observe(ammo, keyword, caliber, silver, Event::restored);
        } else {
            ++result.failed;
            observe(ammo, keyword, caliber, silver, Event::failed);
        }
    };
    for (std::size_t c = 0; c < N; ++c) {
        one(standards[c], standardKeyword, c, false);
        one(silvers[c], silverKeyword, c, true);
    }
    return result;
}
}
