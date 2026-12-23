#pragma once
// (user decisions A1-A13): the selector rules.
// Pure (no engine types) so the unit tests and the pack parser share them.
//  Selector modes: 0 automatic, 1 semi, 2 pump (= hazeMods::actionNames order), 3 the gun's own bolt / lever action;
//  safe (fire blocked, dry click - A10) and unset (old saves / never touched: the gun's own mode, never safe - S5).
//  A6: a Haze gun offers safe + its own mode; an gun pack gun offers safe + the modes its installed receiver lists
//  (`selector set semi,auto`, R2 field); a bolt / lever gun never switches; pump only on a shotgun.
#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

namespace hazeAttach {
inline constexpr std::uint8_t automatic = 0, semi = 1, pump = 2, bolt = 3, safe = 0xFE, unset = 0xFF;
// `selector set <m1>[,<m2>[,<m3>]]` -> code sum (mode + 1) * 4^i, in the listed order (each mode once). nullopt = invalid.
inline std::optional<float> selectorCode(std::string_view list, const std::array<std::string_view, 3>& names) {
    unsigned code = 0, mult = 1, n = 0, seen = 0;
    for (;;) {
        const auto c = list.find(',');
        const auto item = list.substr(0, c);
        int m = -1;
        for (std::size_t i = 0; i < names.size(); ++i) if (names[i] == item) m = static_cast<int>(i);
        if (m < 0 || (seen & (1u << m)) || n >= 3) return std::nullopt;
        seen |= 1u << m; code += static_cast<unsigned>(m + 1) * mult; mult *= 4; ++n;
        if (c == std::string_view::npos) break;
        list.remove_prefix(c + 1);
    }
    return static_cast<float>(code);
}
struct Ring {
    std::array<std::uint8_t, 3> modes{};
    std::uint8_t count = 0;
    constexpr bool has(std::uint8_t m) const { for (std::uint8_t i = 0; i < count; ++i) if (modes[i] == m) return true; return false; }
};
// The non-safe modes offered. own: the gun's mode without the selector (the instance action, else the native mode).
// code: the receiver's list (0 = none). A bolt / lever gun or no list: only `own`. Pump is dropped on a non-shotgun.
constexpr Ring ring(std::uint8_t own, unsigned code, bool boltGun, bool shotgunBase) {
    Ring r{};
    if (!boltGun)
        for (unsigned c = code; c && r.count < 3; c /= 4) {
            if (c % 4 == 0) break;
            const auto m = static_cast<std::uint8_t>(c % 4 - 1);
            if (m == pump && !shotgunBase) continue;
            if (!r.has(m)) r.modes[r.count++] = m;
        }
    if (!r.count) { r.modes[0] = own; r.count = 1; }
    return r;
}
// The selected state: safe, a stored mode the ring offers, else the default (own when offered, else the first mode).
constexpr std::uint8_t current(const Ring& r, std::uint8_t stored, std::uint8_t own) {
    if (stored == safe) return safe;
    if (stored != unset && r.has(stored)) return stored;
    return r.has(own) ? own : r.modes[0];
}
// One selector press: safe -> first mode -> ... -> last mode -> safe.
constexpr std::uint8_t next(const Ring& r, std::uint8_t now) {
    if (now == safe) return r.modes[0];
    for (std::uint8_t i = 0; i < r.count; ++i) if (r.modes[i] == now) return i + 1 < r.count ? r.modes[i + 1] : safe;
    return safe;
}
// The wheel's cells: mod window and selector always, laser / flashlight only when installed. Top, clockwise.
struct Cells { bool laser = false, flashlight = false; constexpr unsigned count() const { return 2u + laser + flashlight; } };
}
