#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

// (0.99.6): Overwatch-style hit marker and kill skull.
// Pure policy: collects the pellets of one shot, picks one marker per shot, and reads the MCM [HitMarker] section.
namespace hazeHitMarkerPolicy {
enum Flag : unsigned { head = 1, critical = 2 };
enum class Kind : std::uint8_t { none, hit, head, critical, criticalHead, kill };
inline constexpr const char* name(Kind k) {
    switch (k) { case Kind::hit: return "hit"; case Kind::head: return "head"; case Kind::critical: return "crit";
                 case Kind::criticalHead: return "crithead"; case Kind::kill: return "kill"; default: return ""; }
}
// the kill skull has its own size and opacity. scale/opacity = hit markers (hit, head, crit, crithead).
struct Settings { bool enabled = true, kill = true, headshot = true, scope = true; float scale = 1.f, killScale = 1.f, opacity = 1.f, killOpacity = 1.f; unsigned style = 0; };
inline constexpr unsigned styleCount = 12;   // N2: 0 = original, 1-11 = HUD preset markers
inline constexpr float minScale = .5f, maxScale = 3.f, minOpacity = 10.f, maxOpacity = 100.f;   // opacity keys are percent

// One marker for the merged flags of every enemy pellet of a shot (or several shots of one frame).
// Headshot marker off: a head hit shows as a normal hit; the critical colour stays.
inline constexpr Kind kind(unsigned flags, const Settings& s) {
    const bool h = s.headshot && (flags & head), c = (flags & critical) != 0;
    return h && c ? Kind::criticalHead : h ? Kind::head : c ? Kind::critical : Kind::hit;
}

// Pellets of one shell arrive on different job threads; they are merged by shot key and shown after `delay`.
// update = this shot/target was already shown (with shownFlags) and a late pellet added a new flag. (
// C08-F01): "already shown" is its own field, because a plain hit is shown with flags 0 and shownFlags alone cannot say so.
struct Entry { std::uint64_t shot = 0; std::uint32_t target = 0; unsigned flags = 0; bool combatHint = false; double first = 0; unsigned shownFlags = 0; bool update = false; };
// a pellet arriving after its shot was shown (job-thread delay > `delay`) used to start a
// second marker. Shown shots are remembered for `lateWindow` in a fixed table: a late pellet with nothing new is merged
// away; one that adds a flag (head/critical) becomes an update entry. Bounded: N rows, oldest replaced, no waiting.
// Scope: pellets of the same shell and target are merged into one marker
// while they arrive within lateWindow of that shell/target's FIRST FLUSH (remember() in flush(), which runs before the
// hostility/scope/display filters; an update does not extend it) and the row is among the last N remembered rows.
// A later pellet, or one for another target, is a new marker. mergeDelay is a minimum wait; the hostility check runs
// on the next main update after it, with no upper time bound. lateWindow and N are a bounded policy, not measured
// worst-case job-thread delays; their adequacy is a game test item.
inline constexpr double lateWindow = .5;
template <std::size_t N = 64>
class Collector {
    struct Shown { std::uint64_t shot = 0; std::uint32_t target = 0; unsigned flags = 0; double at = -1e9; };
    std::array<Entry, N> slots{};
    std::size_t count = 0;
    std::array<Shown, N> shown{};
    std::size_t shownNext = 0;
    Shown* findShown(std::uint64_t shot, std::uint32_t target, double now) {
        for (auto& s : shown) if (s.shot == shot && s.target == target && now >= s.at && now - s.at <= lateWindow) return &s;
        return nullptr;
    }
    void remember(const Entry& e, double now) {
        if (auto s = findShown(e.shot, e.target, now)) { s->flags |= e.flags; return; }
        shown[shownNext] = {e.shot, e.target, e.flags, now}; shownNext = (shownNext + 1) % N;
    }
public:
    std::size_t size() const { return count; }
    // Same shot and target: OR the flags (any pellet to the head makes it a head hit).
    void add(std::uint64_t shot, std::uint32_t target, unsigned flags, bool combatHint, double now) {
        for (std::size_t i = 0; i < count; ++i)
            if (slots[i].shot == shot && slots[i].target == target) { slots[i].flags |= flags; slots[i].combatHint |= combatHint; return; }
        unsigned before = 0; bool wasShown = false;
        if (const auto s = findShown(shot, target, now)) {
            if (!(flags & ~s->flags)) return;            // late pellet, nothing new: part of the marker already shown
            before = s->flags; wasShown = true; flags |= s->flags;   // late pellet adds head/critical: an update entry
        }
        if (count == N) { std::move(slots.begin() + 1, slots.end(), slots.begin()); --count; }   // drop the oldest
        slots[count++] = {shot, target, flags, combatHint, now, before, wasShown};
    }
    bool pendingFor(std::uint32_t target) const {
        for (std::size_t i = 0; i < count; ++i) if (slots[i].target == target) return true;
        return false;
    }
    // Removes every entry older than `delay` and calls emit(entry) for each, oldest first.
    template <class F> void flush(double now, double delay, F emit) {
        std::size_t kept = 0;
        for (std::size_t i = 0; i < count; ++i) {
            if (!std::isfinite(now) || now - slots[i].first >= delay) { remember(slots[i], now); emit(slots[i]); }
            else slots[kept++] = slots[i];
        }
        count = kept;
    }
    void clear() { count = 0; shown = {}; shownNext = 0; }
};

// The display gate of update(): a new marker always shows; an update only when the marker kind actually changes
// (e.g. hit -> head with the headshot marker ON; nothing with it OFF; crit -> crit+head).
inline constexpr bool showUpdate(const Entry& e, const Settings& s) { return !e.update || kind(e.flags, s) != kind(e.shownFlags, s); }

// Targets that took an enemy Haze hit recently: a later player kill of one shows the skull (DOT kills included).
template <std::size_t N = 32>
class RecentEnemies {
    struct Row { std::uint32_t id = 0; double at = -1e9; };
    std::array<Row, N> rows{};
public:
    void mark(std::uint32_t id, double now) {
        auto* slot = &rows[0];
        for (auto& r : rows) { if (r.id == id) { slot = &r; break; } if (r.at < slot->at) slot = &r; }
        *slot = {id, now};
    }
    bool recent(std::uint32_t id, double now, double window) const {
        for (const auto& r : rows) if (r.id == id && now - r.at <= window && now >= r.at) return true;
        return false;
    }
    void clear() { rows = {}; }
};

// the death event named the player as the killer of an
// enemy a follower's Haze shotgun finished 0.8 s after the player's hit (log 03:40:25). Who hit last is taken from the hit
// events instead, in the engine's own event order: the skull needs the player's hit to be the latest one on that target.
template <std::size_t N = 64>
class LastHitters {
    struct Row { std::uint32_t id = 0; std::uint64_t seq = 0; bool player = false; };
    std::array<Row, N> rows{};
    std::uint64_t next = 1;
public:
    void note(std::uint32_t id, bool byPlayer) {
        if (!id) return;
        auto* slot = &rows[0];
        for (auto& r : rows) { if (r.id == id) { slot = &r; break; } if (r.seq < slot->seq) slot = &r; }
        *slot = {id, next++, byPlayer};
    }
    // 1 = the player hit last, 0 = someone else did, -1 = no hit seen (the skull keeps its old rule)
    [[nodiscard]] int lastByPlayer(std::uint32_t id) const {
        for (const auto& r : rows) if (r.id == id && r.seq) return r.player ? 1 : 0;
        return -1;
    }
    void clear() { rows = {}; next = 1; }
};
[[nodiscard]] constexpr bool killCredited(bool playerHitRecently, int lastByPlayer) { return playerHitRecently && lastByPlayer != 0; }

// MCM Helper INI: [HitMarker] bEnabled, bKill, bHeadshot, bScope, fScale, fKillScale, fOpacity, fKillOpacity (10-100 %), iStyle (0-11). Other sections and bad values are ignored.
inline void readLine(std::string_view line, bool& inSection, Settings& s) {
    auto trim = [](std::string_view v) { while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.remove_prefix(1);
                                        while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.remove_suffix(1); return v; };
    line = trim(line);
    if (line.empty() || line.front() == ';' || line.front() == '#') return;
    if (line.front() == '[') { inSection = line == "[HitMarker]"; return; }
    if (!inSection) return;
    const auto eq = line.find('='); if (eq == std::string_view::npos) return;
    const auto key = trim(line.substr(0, eq)); auto value = trim(line.substr(eq + 1));
    if (const auto c = value.find(';'); c != std::string_view::npos) value = trim(value.substr(0, c));
    if (value.empty()) return;
    const std::string text(value); char* end = nullptr; const double v = std::strtod(text.c_str(), &end);
    if (end != text.c_str() + text.size() || !std::isfinite(v)) return;
    if (key == "bEnabled") s.enabled = v != 0; else if (key == "bKill") s.kill = v != 0;
    else if (key == "bHeadshot") s.headshot = v != 0; else if (key == "bScope") s.scope = v != 0;
    else if (key == "fScale" && v >= minScale && v <= maxScale) s.scale = static_cast<float>(v);
    else if (key == "fKillScale" && v >= minScale && v <= maxScale) s.killScale = static_cast<float>(v);
    else if (key == "fOpacity" && v >= minOpacity && v <= maxOpacity) s.opacity = static_cast<float>(v / 100);
    else if (key == "fKillOpacity" && v >= minOpacity && v <= maxOpacity) s.killOpacity = static_cast<float>(v / 100);
    else if (key == "iStyle" && v >= 0 && v < styleCount && std::floor(v) == v) s.style = static_cast<unsigned>(v);
}
}
