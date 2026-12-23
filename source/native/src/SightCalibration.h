#pragma once
// (-17, keys "단축키는 방향키로"): first-person sight-line calibration.
// A pack gun's sight line (an installed look's MODANCHOR sightline, else its SIGHTLINE) can be moved in game, per gun form
// (plugin + local) x sight look (list/id, "-" = the gun's own line). The stored line replaces the pack line while its stored
// base still equals the pack line (after the pack generator bakes it into the pack data, the entry stops applying by itself).
// File (one line per entry, read on data load and on MCM close, written on every change):
//   Data/SKSE/Plugins/HazeArsenal/SightCalibration.txt
//   SIGHTCAL|<plugin>|0x<local>|<list>/<look id> or -|<base rear x,y,z>|<base front x,y,z>|<rear x,y,z>|<front x,y,z>
// Coordinates: the pack sight-line frame (gun model, +Y forward), 3 decimals, like MODANCHOR sightline / SIGHTLINE.
// the "-" entry (the gun's own line, no sight) is also a delta (line - base, rear and front) added to
// every sight of that gun that has no entry of its own (a sight entry wins for that sight).
// the eye-to-sight distance per gun x sight, in the same file:
//   EYECAL|<plugin>|0x<local>|<list>/<look id> or -|<distance 3-40>
// No entry = the default (the pack look's eyedistance, else the MCM distance).
// Pure policy here (no game types): the tests include it directly.
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>
#include <string>
#include <vector>
namespace hazeSightCal {
using Line = std::array<float, 6>;   // rear x,y,z, front x,y,z
inline constexpr Line barrel{0.f, 0.f, 0.f, 0.f, 100.f, 0.f};   // no pack line: the barrel +Y the aim lock already uses
inline constexpr float defaultStep = 0.01f, minStep = 0.001f, maxStep = 0.1f;
inline constexpr const char* path = "Data/SKSE/Plugins/HazeArsenal/SightCalibration.txt";
struct Entry { std::string plugin; std::uint32_t local = 0; std::string look; Line base{}, line{}; };
struct Eye { std::string plugin; std::uint32_t local = 0; std::string look; float distance = 12.f; };
inline constexpr float minEye = 3.f, maxEye = 40.f, eyeStep = 0.5f, eyeFineStep = 0.1f;
inline std::string lower(std::string s) { for (auto& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a'); return s; }
inline std::string key(const std::string& plugin, std::uint32_t local, const std::string& look) {
    char b[16]; std::snprintf(b, sizeof b, "%X", static_cast<unsigned>(local)); return lower(plugin) + "|" + b + "|" + lower(look.empty() ? "-" : look);
}
inline bool same(const Line& a, const Line& b) { for (int i = 0; i < 6; ++i) if (!(std::fabs(a[i] - b[i]) <= 0.0006f)) return false; return true; }
enum class Move { translate, tilt };
// dx: model +X, dz: model +Z. translate moves both points (parallel), tilt only the front point.
inline Line moved(Line l, Move m, float dx, float dz) {
    if (m == Move::translate) { l[0] += dx; l[2] += dz; }
    l[3] += dx; l[5] += dz; return l;
}
// The pack loader's own limits (GunPackPolicy sightPoints): length >= 1 and within 10 degrees of +Y.
inline bool valid(const Line& l) {
    for (float v : l) if (!std::isfinite(v)) return false;
    const float x = l[3] - l[0], y = l[4] - l[1], z = l[5] - l[2], n = std::sqrt(x * x + y * y + z * z);
    return n >= 1.f && y / n >= std::cos(10.f * 3.14159265f / 180.f);
}
inline float scaledStep(float s, bool up) { const float v = up ? s * 10.f : s / 10.f; return v < minStep ? minStep : v > maxStep ? maxStep : v; }
inline float round3(float v) { const float r = std::round(v * 1000.f) / 1000.f; return r == 0.f ? 0.f : r; }
inline Line rounded(Line l) { for (auto& v : l) v = round3(v); return l; }
inline std::string triple(const Line& l, int o) { char b[96]; std::snprintf(b, sizeof b, "%.3f,%.3f,%.3f", round3(l[o]), round3(l[o + 1]), round3(l[o + 2])); return b; }
inline std::string format(const Entry& e) {
    char b[16]; std::snprintf(b, sizeof b, "0x%X", static_cast<unsigned>(e.local));
    return "SIGHTCAL|" + e.plugin + "|" + b + "|" + (e.look.empty() ? "-" : e.look) + "|" + triple(e.base, 0) + "|" + triple(e.base, 3) + "|" + triple(e.line, 0) + "|" + triple(e.line, 3);
}
inline bool parseTriple(const std::string& s, Line& l, int o) {
    std::istringstream in(s); float a, b, c; char x, y;
    if (!(in >> a >> x >> b >> y >> c) || x != ',' || y != ',' || !std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c)) return false;
    l[o] = a; l[o + 1] = b; l[o + 2] = c; return true;
}
inline std::optional<Entry> parse(const std::string& text) {
    std::vector<std::string> f; std::string cur;
    for (char c : text) { if (c == '\r') continue; if (c == '|') { f.push_back(cur); cur.clear(); } else cur += c; }
    f.push_back(cur);
    if (f.size() != 8 || f[0] != "SIGHTCAL" || f[1].empty() || f[3].empty()) return std::nullopt;
    Entry e; e.plugin = f[1]; e.look = f[3] == "-" ? "" : f[3];
    try { std::size_t n = 0; const auto v = std::stoul(f[2], &n, 16); if (n != f[2].size() || v > 0xFFFFFFu) return std::nullopt; e.local = static_cast<std::uint32_t>(v); }
    catch (...) { return std::nullopt; }
    if (!parseTriple(f[4], e.base, 0) || !parseTriple(f[5], e.base, 3) || !parseTriple(f[6], e.line, 0) || !parseTriple(f[7], e.line, 3)) return std::nullopt;
    if (!valid(e.line)) return std::nullopt;
    return e;
}
// EYECAL lines.
inline float eyeClamp(float d) { return d < minEye ? minEye : d > maxEye ? maxEye : d; }
inline std::string formatEye(const Eye& e) {
    char b[16]; std::snprintf(b, sizeof b, "0x%X", static_cast<unsigned>(e.local)); char d[32]; std::snprintf(d, sizeof d, "%.3f", round3(e.distance));
    return "EYECAL|" + e.plugin + "|" + b + "|" + (e.look.empty() ? "-" : e.look) + "|" + d;
}
inline std::optional<Eye> parseEye(const std::string& text) {
    std::vector<std::string> f; std::string cur;
    for (char c : text) { if (c == '\r') continue; if (c == '|') { f.push_back(cur); cur.clear(); } else cur += c; }
    f.push_back(cur);
    if (f.size() != 5 || f[0] != "EYECAL" || f[1].empty() || f[3].empty()) return std::nullopt;
    Eye e; e.plugin = f[1]; e.look = f[3] == "-" ? "" : f[3];
    try { std::size_t n = 0; const auto v = std::stoul(f[2], &n, 16); if (n != f[2].size() || v > 0xFFFFFFu) return std::nullopt; e.local = static_cast<std::uint32_t>(v);
          n = 0; const float d = std::stof(f[4], &n); if (n != f[4].size() || !std::isfinite(d) || d < minEye || d > maxEye) return std::nullopt; e.distance = d; }
    catch (...) { return std::nullopt; }
    return e;
}
// The store (main thread; the lock only guards the rare file reload against an MCM close).
struct Store {
    std::mutex lock; std::map<std::string, Entry> entries; std::map<std::string, Eye> eyes; unsigned revision = 0; unsigned rejected = 0;   // eyes
    void read(std::istream& in) {
        std::scoped_lock g(lock); entries.clear(); eyes.clear(); rejected = 0; std::string l;
        while (std::getline(in, l)) { if (l.empty() || l[0] == '#' || l == "\r") continue;
            if (auto e = parse(l)) entries[key(e->plugin, e->local, e->look)] = *e;
            else if (auto y = parseEye(l)) eyes[key(y->plugin, y->local, y->look)] = *y;
            else ++rejected; }
        ++revision;
    }
    void write(std::ostream& out) {
        std::scoped_lock g(lock);
        out << "# Haze first-person sight-line calibration. One line per gun x sight; read by the pack generator.\n";
        out << "# SIGHTCAL|<plugin>|0x<local>|<list>/<look id> or -|<base rear>|<base front>|<rear>|<front>\n";
        out << "# EYECAL|<plugin>|0x<local>|<list>/<look id> or -|<eye-to-sight distance 3-40>   (Z50)\n";
        for (const auto& [k, e] : entries) out << format(e) << "\n";
        for (const auto& [k, e] : eyes) out << formatEye(e) << "\n";
    }
    // The line to use (lock held): the look's own entry while its base equals packLine; else, for a sight, packLine plus the
    // gun's base delta (the "-" entry, while its base equals gunLine); else packLine. gunLine: the gun's own pack line
    // (SIGHTLINE, else the barrel). For look "" packLine is gunLine.
    Line resolve(const std::string& plugin, std::uint32_t local, const std::string& look, const Line& packLine, const Line& gunLine) {
        const auto it = entries.find(key(plugin, local, look));
        if (it != entries.end() && same(it->second.base, packLine)) return it->second.line;
        if (look.empty()) return packLine;
        const auto b = entries.find(key(plugin, local, ""));
        if (b == entries.end() || !same(b->second.base, gunLine)) return packLine;
        Line d = packLine; for (int i = 0; i < 6; ++i) d[i] += b->second.line[i] - b->second.base[i];
        return valid(d) ? d : packLine;
    }
    Line apply(const std::string& plugin, std::uint32_t local, const std::string& look, const Line& packLine, const Line& gunLine) {
        std::scoped_lock g(lock); return resolve(plugin, local, look, packLine, gunLine);
    }
    Line apply(const std::string& plugin, std::uint32_t local, const std::string& look, const Line& packLine) { return apply(plugin, local, look, packLine, packLine); }
    // One move from the line in use; stored as the look's own entry (base = its pack line). Nothing when it would leave the
    // pack loader's limits.
    std::optional<Line> move(const std::string& plugin, std::uint32_t local, const std::string& look, const Line& packLine, const Line& gunLine,
                             Move m, float dx, float dz) {
        std::scoped_lock g(lock); const auto k = key(plugin, local, look);
        const Line to = rounded(moved(resolve(plugin, local, look, packLine, gunLine), m, dx, dz));
        if (!valid(to)) return std::nullopt;
        entries[k] = Entry{plugin, local, look, rounded(packLine), to}; ++revision; return to;
    }
    std::optional<Line> move(const std::string& plugin, std::uint32_t local, const std::string& look, const Line& packLine, Move m, float dx, float dz) {
        return move(plugin, local, look, packLine, packLine, m, dx, dz);
    }
    // the stored eye-to-sight distance of this gun x sight (none = the default).
    std::optional<float> eye(const std::string& plugin, std::uint32_t local, const std::string& look) {
        std::scoped_lock g(lock); const auto it = eyes.find(key(plugin, local, look)); if (it == eyes.end()) return std::nullopt; return it->second.distance;
    }
    float setEye(const std::string& plugin, std::uint32_t local, const std::string& look, float distance) {
        std::scoped_lock g(lock); const float d = round3(eyeClamp(std::isfinite(distance) ? distance : maxEye));
        eyes[key(plugin, local, look)] = Eye{plugin, local, look, d}; ++revision; return d;
    }
    bool resetEye(const std::string& plugin, std::uint32_t local, const std::string& look) {
        std::scoped_lock g(lock); const bool erased = eyes.erase(key(plugin, local, look)) > 0; if (erased) ++revision; return erased;
    }
    bool hasOwn(const std::string& plugin, std::uint32_t local, const std::string& look) { std::scoped_lock g(lock); return entries.count(key(plugin, local, look)) > 0; }
    bool reset(const std::string& plugin, std::uint32_t local, const std::string& look) {
        std::scoped_lock g(lock); const bool erased = entries.erase(key(plugin, local, look)) > 0; if (erased) ++revision; return erased;
    }
};
inline Store store;
// the mode off empties the store (nothing applies, the file is not read).
inline void clear() { std::scoped_lock g(store.lock); if (!store.entries.empty() || !store.eyes.empty() || store.rejected) { store.entries.clear(); store.eyes.clear(); store.rejected = 0; ++store.revision; } }
// a file that exists but cannot be opened keeps the values in memory; a missing file = none saved.
inline void load() { std::error_code ec; std::ifstream in(path); if (in) store.read(in); else if (!std::filesystem::exists(path, ec)) { std::istringstream none; store.read(none); } }
// Written to <file>.tmp, then renamed over the file (a crash mid-write leaves the old file whole).
inline bool save() {
    std::error_code ec; const std::filesystem::path target(path); std::filesystem::create_directories(target.parent_path(), ec);
    auto tmp = target; tmp += ".tmp";
    { std::ofstream out(tmp, std::ios::trunc); if (!out) return false; store.write(out); out.flush(); if (!out) { std::filesystem::remove(tmp, ec); return false; } }
    std::filesystem::rename(tmp, target, ec); if (ec) { std::filesystem::remove(tmp, ec); return false; }
    return true;
}
}
