#pragma once
#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// the
// first-person view data of the core guns, Data/SKSE/Plugins/HazeArsenal/HazeCoreView.txt. A pack gun gives the same data in
// its own file (SIGHTLINE / MODANCHOR sightline / SHOTVISUAL / POSE ready); a core gun a pack replaced uses the pack's only.
//   HazeCoreView|1
//   SIGHTLINE|0x<local>|<part id or ->|<rear x,y,z>|<front x,y,z>[|<eye distance 3-40>]
//        the sight line in the weapon model frame (the model drawn in first person). "-" = the gun without a sight part; a part
//        line is used while that part is installed (first matching line). The eye distance (the lens = the front point for a
//        part) replaces the MCM one; the calibration of the player always comes first.
//   SHOTLAYER|0x<local>      the gun's PartMotion body layer replaces the Haze mesh recoil pulse in first person
//   SIGHTFOLD|0x<local>|<names shown while up>|<names shown while folded>|<rear x,y,z>|<front x,y,z>|<eye distance>
//        back-up sights that fold (Y menu card "sight"): model part names, comma separated, and the sight line while folded.
//        Without a sight part they are up by default, with one (a SIGHTLINE part installed) folded; the card flips it.
//   SCOPE|0x<local>          the gun's own model carries a scope: scope picture in first-person ADS like a scope part
//   HIPREADY|0x<local>       first person: a hip shot keeps the hip pose (no 1 s raise to the ADS pose)
//   SLIDE|0x<local>|<R|L>|<node>|<rest x,y,z>|<travel x,y,z>   the slide of a pistol: its node, its closed place and the
//        move to fully open, in the parent frame (SlideMotion.h). L = the akimbo left gun. It makes no sight data of its own.
namespace hazeCoreView {
using Line = std::array<float, 6>;
struct Sight { std::string part; Line line{}; float eye = 0.f; };
struct Fold { std::vector<std::string> up, down; Sight sight; };   // sight.part = "folded" (its own calibration)
struct Gun { std::uint32_t local = 0; std::vector<Sight> sights; std::optional<Fold> fold; bool shotLayer = false, hipReady = false, scope = false; };
struct Slide { std::uint32_t local = 0; bool left = false; std::string node; std::array<float, 3> rest{}, travel{}; };
struct Table {
    std::vector<Gun> guns; std::vector<Slide> slides; unsigned rejected = 0; std::string firstError; bool header = false;
    [[nodiscard]] const Gun* find(std::uint32_t local) const { for (const auto& g : guns) if (g.local == local) return &g; return nullptr; }
    [[nodiscard]] const Slide* slide(std::uint32_t local, int hand) const { for (const auto& s : slides) if (s.local == local && s.left == (hand != 0)) return &s; return nullptr; }
    Gun& at(std::uint32_t local) { for (auto& g : guns) if (g.local == local) return g; guns.push_back(Gun{}); guns.back().local = local; return guns.back(); }
};
inline std::vector<std::string_view> split(std::string_view s, char c) {
    std::vector<std::string_view> out; for (;;) { const auto i = s.find(c); out.push_back(s.substr(0, i)); if (i == s.npos) return out; s.remove_prefix(i + 1); }
}
inline std::optional<float> number(std::string_view s) {
    float v = 0; const auto r = std::from_chars(s.data(), s.data() + s.size(), v);
    if (s.empty() || r.ec != std::errc{} || r.ptr != s.data() + s.size() || !std::isfinite(v) || std::fabs(v) > 500.f) return std::nullopt; return v;
}
inline std::optional<std::uint32_t> local(std::string_view s) {
    if (s.size() < 3 || s.size() > 8 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return std::nullopt;
    std::uint32_t v = 0; const auto r = std::from_chars(s.data() + 2, s.data() + s.size(), v, 16);
    if (r.ec != std::errc{} || r.ptr != s.data() + s.size() || !v) return std::nullopt; return v;
}
// The same limits as a pack line: length >= 1 and within 10 degrees of the model's +Y.
inline std::optional<Line> line(std::string_view rear, std::string_view front) {
    Line l{}; for (int k = 0; k < 2; ++k) { const auto f = split(k ? front : rear, ','); if (f.size() != 3) return std::nullopt;
        for (int i = 0; i < 3; ++i) { const auto v = number(f[static_cast<std::size_t>(i)]); if (!v) return std::nullopt; l[static_cast<std::size_t>(3 * k + i)] = *v; } }
    const double x = l[3] - l[0], y = l[4] - l[1], z = l[5] - l[2], n = std::sqrt(x * x + y * y + z * z);
    if (!(n >= 1) || y / n < 0.98480775301) return std::nullopt; return l;
}
inline Table parse(std::string_view text) {
    Table t; unsigned no = 0; if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    for (auto raw : split(text, '\n')) {
        ++no; if (!raw.empty() && raw.back() == '\r') raw.remove_suffix(1); if (raw.empty() || raw[0] == '#') continue;
        const auto f = split(raw, '|'); const auto bad = [&](const char* why) { if (!t.rejected++) t.firstError = "line " + std::to_string(no) + ": " + why; };
        if (!t.header) { if (f.size() == 2 && f[0] == "HazeCoreView" && f[1] == "1") { t.header = true; continue; } bad("header HazeCoreView|1 expected"); return t; }
        const auto id = f.size() > 1 ? local(f[1]) : std::nullopt; if (!id) { bad("form id"); continue; }
        if (f[0] == "SIGHTLINE") {
            if (f.size() != 5 && f.size() != 6) { bad("SIGHTLINE needs 5 or 6 fields"); continue; }
            const auto l = line(f[3], f[4]); const auto eye = f.size() == 6 ? number(f[5]) : std::optional<float>(0.f);
            if (f[2].empty() || !l || !eye || (f.size() == 6 && (*eye < 3.f || *eye > 40.f))) { bad("SIGHTLINE points or eye distance"); continue; }
            const std::string part = f[2] == "-" ? "" : std::string(f[2]); auto& g = t.at(*id); bool dup = false; for (const auto& s : g.sights) dup |= s.part == part;
            if (dup) { bad("SIGHTLINE given twice"); continue; } g.sights.push_back({part, *l, *eye});
        } else if (f[0] == "SIGHTFOLD") {
            if (f.size() != 7) { bad("SIGHTFOLD needs 7 fields"); continue; }
            const auto l = line(f[4], f[5]); const auto eye = number(f[6]); Fold x; bool ok = l && eye && *eye >= 3.f && *eye <= 40.f;
            for (int k = 0; k < 2; ++k) for (const auto n : split(k ? f[3] : f[2], ',')) { ok = ok && !n.empty() && n.size() < 64; (k ? x.down : x.up).emplace_back(n); }
            auto& g = t.at(*id); if (!ok || g.fold || x.up.size() > 16 || x.down.size() > 16) { bad("SIGHTFOLD names, points or given twice"); continue; }
            x.sight = {"folded", *l, *eye}; g.fold = std::move(x);
        } else if (f[0] == "SHOTLAYER" && f.size() == 2) t.at(*id).shotLayer = true;
        else if (f[0] == "HIPREADY" && f.size() == 2) t.at(*id).hipReady = true;
        else if (f[0] == "SCOPE" && f.size() == 2) t.at(*id).scope = true;
        else if (f[0] == "SLIDE") {   // V5
            Slide s; s.local = *id; bool ok = f.size() == 6 && (f[2] == "R" || f[2] == "L") && !f[3].empty() && f[3].size() < 64;
            for (int k = 0; ok && k < 2; ++k) { const auto p = split(f[4 + static_cast<std::size_t>(k)], ','); ok = p.size() == 3; for (std::size_t i = 0; ok && i < 3; ++i) { const auto v = number(p[i]); ok = v.has_value(); if (ok) (k ? s.travel : s.rest)[i] = *v; } }
            const float n = s.travel[0] * s.travel[0] + s.travel[1] * s.travel[1] + s.travel[2] * s.travel[2]; if (ok) { s.left = f[2] == "L"; s.node = f[3]; }
            if (!ok || n < .01f || n > 100.f || t.slide(s.local, s.left)) { bad("SLIDE hand, node, points or given twice"); continue; } t.slides.push_back(std::move(s));
        } else bad("unknown record");
    }
    return t;
}
// The sight in use: the first line whose part is installed, else the gun's own ("-"), else none.
template <class Parts> const Sight* optic(const Gun& g, const Parts& parts) {
    for (const auto& s : g.sights) if (!s.part.empty()) for (const auto& p : parts) if (p == s.part) return &s;
    return nullptr;
}
template <class Parts> const Sight* choose(const Gun& g, const Parts& parts, bool folded = false) {
    if (const auto* s = optic(g, parts)) return s;
    if (folded && g.fold) return &g.fold->sight;
    for (const auto& s : g.sights) if (s.part.empty()) return &s; return nullptr;
}
}
