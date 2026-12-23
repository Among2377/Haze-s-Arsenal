#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <cstdlib>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <future>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

// gun part motion player (design:.
// Moving parts inside a weapon model (lever, hammer, bolt, loading gate, charging handle, dust cover, cylinder ...) are
// played from per-gun data files, in step with the body animation. Skyrim's character skeleton has no weapon-part bones,
// so the parts are driven here on the weapon NIF's own nodes, by name.
// Generic by design (more guns and gun families with other mechanics, e.g. an M4, are added later as
// data only): this code knows no gun types; a data file lists node names and per-frame tracks.
// Pure: no SKSE / RE types. The engine side supplies a Binder (find a node, read its rest pose, write a pose) and calls
// event()/update()/interrupt() from the main thread.
namespace hazePartMotion {

// ---------------------------------------------------------------------------------------------------------------- data
// hasVisible: the pose sets the node's culling - only a track with a v channel (and the rest pose of a node
// such a track drove) does; other tracks leave the culling to the core (magazine display, hide lists).
struct Pose { std::array<float, 3> t{0, 0, 0}; std::array<float, 4> q{0, 0, 0, 1}; float s = 1; bool visible = true; bool hasVisible = true; };
struct Track {
    std::string node;
    bool hasT = false, hasQ = false, hasS = false, hasV = false;
    std::vector<std::array<float, 3>> t; std::vector<std::array<float, 4>> q; std::vector<float> s; std::vector<std::uint8_t> v;
};
// rest / hold: the clip writes absolute node poses (parts of the gun model); at the end the nodes go back to rest or keep
// the last value. add / addloop: an additive layer on top of whatever the animation set this frame (body bones such as
// NPC COM in 1st person: jump, landing, sway); the track values are deltas, "add" plays once, "addloop" repeats until
// another clip starts or the player is interrupted. Nothing is restored for layers (the animation rewrites the bone).
// loop = a part clip (absolute poses, like rest / hold) that repeats until another clip starts
// or the player is interrupted (a spinning barrel); its nodes go back to rest then.
enum class End : std::uint8_t { rest, hold, add, addloop, loop };
enum class View : std::uint8_t { third = 0, first = 1 };
struct Clip { View view = View::third; std::string id; float fps = 30; unsigned frames = 0; End end = End::rest; std::string body; std::vector<Track> tracks;
              [[nodiscard]] float duration() const { return frames > 1 ? (frames - 1) / fps : 0.0f; } };
enum class Magazine : std::uint8_t { haze, tracks };
inline std::string lower_(std::string_view s) { std::string o(s); for (auto& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return o; }
struct Trigger { std::string event; View view = View::first; std::string clip; };   // graph event (lower case) -> clip
struct Gun {
    std::string pack, id, plugin, editorId, model; std::uint32_t formId = 0; Magazine magazine = Magazine::haze;
    std::vector<Clip> clips; std::vector<Trigger> triggers;
    // clips a graph event starts besides "HazePartMotion.<clip>" (e.g. the engine's own jump events), for one view
    [[nodiscard]] std::vector<const Clip*> triggered(std::string_view tag, View view) const {
        std::vector<const Clip*> out; const auto t = lower_(tag);
        for (const auto& tr : triggers) if (tr.view == view && tr.event == t) if (auto c = clip(view, tr.clip)) out.push_back(c);
        return out;
    }
    [[nodiscard]] const Clip* clip(View view, std::string_view id_) const {
        for (const auto& c : clips) if (c.view == view && c.id == id_) return &c;
        return nullptr;
    }
};

inline std::string lower(std::string_view s) { std::string o(s); for (auto& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c))); return o; }

// ------------------------------------------------------------------------------------------------------------ text format
// One gun per file, '|' separated (like HazeGunTable.txt); '#' starts a comment line.
//   HazePartMotion|1
//   gun|<pack>|<id>|<plugin>|<0xFormID local or 0>|<EditorID or ->|<model>|<haze|tracks>
//   clip|<3p|1p>|<clip id>|<fps>|<frames>|<rest|hold|add|addloop|loop>|<body clip or ->
//   trigger|<graph event>|<3p|1p>|<clip id>                (optional; the clip must exist in the file)
//   track|<node>|<channels: any of t q s v, e.g. tq>
//   k|<values for the channels in t q s v order>          (exactly <frames> k lines per track)
// Any error rejects the whole file (nothing of it is used); the first error is reported.
struct ParseResult { std::optional<Gun> gun; std::string error; unsigned line = 0; };
namespace detail {
// (1.0): the fields of one line without a heap allocation. No line kind has more than 10 fields; more than the array holds
// only counts up, so every field-count check refuses the line as before.
struct Fields {
    std::array<std::string_view, 16> v{}; std::size_t n = 0;
    void push_back(std::string_view s) { if (n < v.size()) v[n] = s; ++n; }
    [[nodiscard]] std::size_t size() const { return n; }
    [[nodiscard]] bool empty() const { return !n; }
    [[nodiscard]] std::string_view operator[](std::size_t i) const { return v[i]; }
};
inline Fields split(std::string_view line) {
    Fields f; std::size_t a = 0;
    for (std::size_t i = 0; i <= line.size(); ++i) if (i == line.size() || line[i] == '|') {
        auto v = line.substr(a, i - a);
        while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.remove_prefix(1);
        while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '\r')) v.remove_suffix(1);
        f.push_back(v); a = i + 1;
    }
    return f;
}
inline bool num(std::string_view s, float& out, float lo = -1e6f, float hi = 1e6f) {
    if (s.empty()) return false; double v = 0;
    // from_chars takes plain decimal text; anything it does not take whole ("+1", hex, out of range) goes the old way.
    if (const auto r = std::from_chars(s.data(), s.data() + s.size(), v); r.ec != std::errc{} || r.ptr != s.data() + s.size()) {
        const std::string t(s); char* end = nullptr; v = std::strtod(t.c_str(), &end);
        if (end != t.c_str() + t.size()) return false;
    }
    if (!std::isfinite(v) || v < lo || v > hi) return false; out = static_cast<float>(v); return true;
}
inline bool hex(std::string_view s, std::uint32_t& out) {
    if (s == "0") { out = 0; return true; }
    if (s.size() < 3 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X')) return false;
    const std::string t(s.substr(2)); char* end = nullptr; const auto v = std::strtoul(t.c_str(), &end, 16);
    if (end != t.c_str() + t.size() || v > 0xFFFFFF) return false; out = static_cast<std::uint32_t>(v); return true;
}
}  // namespace detail

inline ParseResult parse(std::string_view text) {
    using detail::split; using detail::num;
    ParseResult r; Gun g; bool header = false, haveGun = false; Clip* clip = nullptr; Track* track = nullptr; unsigned lineNo = 0;
    auto fail = [&](std::string why) { r.error = std::move(why); r.line = lineNo; r.gun.reset(); return r; };
    auto closeTrack = [&]() -> bool { return !track || (track->hasT ? track->t.size() : track->hasQ ? track->q.size() : track->hasS ? track->s.size() : track->v.size()) == clip->frames; };
    std::size_t pos = 0;
    while (pos <= text.size()) {
        const auto nl = text.find('\n', pos); const auto raw = text.substr(pos, nl == std::string_view::npos ? text.size() - pos : nl - pos);
        pos = nl == std::string_view::npos ? text.size() + 1 : nl + 1; ++lineNo;
        auto f = split(raw); if (f.empty() || f[0].empty() || f[0][0] == '#') continue;
        const auto k = f[0];
        if (!header) { if (k != "HazePartMotion" || f.size() != 2 || f[1] != "1") return fail("header: expected HazePartMotion|1"); header = true; continue; }
        if (k == "gun") {
            if (haveGun || f.size() != 8) return fail("gun: 8 fields, once");
            g.pack = f[1]; g.id = f[2]; g.plugin = lower(f[3]); g.editorId = f[5] == "-" ? "" : lower(f[5]); g.model = f[6];
            if (g.pack.empty() || g.id.empty() || g.plugin.empty() || g.model.empty()) return fail("gun: empty field");
            if (!detail::hex(f[4], g.formId)) return fail("gun: form id");
            if (!g.formId && g.editorId.empty()) return fail("gun: needs a form id or an EditorID");
            if (f[7] == "haze") g.magazine = Magazine::haze; else if (f[7] == "tracks") g.magazine = Magazine::tracks; else return fail("gun: magazine haze|tracks");
            haveGun = true; continue;
        }
        if (!haveGun) return fail("gun line must come first");
        if (k == "trigger") {
            if (f.size() != 4 || f[1].empty() || f[3].empty()) return fail("trigger: 4 fields");
            Trigger t; t.event = lower(f[1]); t.clip = lower(f[3]);
            if (f[2] == "3p") t.view = View::third; else if (f[2] == "1p") t.view = View::first; else return fail("trigger: view 3p|1p");
            g.triggers.push_back(std::move(t)); continue;
        }
        if (k == "clip") {
            if (clip && !closeTrack()) return fail("track frame count");
            if (f.size() != 7) return fail("clip: 7 fields");
            Clip c; if (f[1] == "3p") c.view = View::third; else if (f[1] == "1p") c.view = View::first; else return fail("clip: view 3p|1p");
            c.id = lower(f[2]); float frames = 0;
            if (c.id.empty() || g.clip(c.view, c.id)) return fail("clip: empty or duplicate id");
            if (!num(f[3], c.fps, 1, 240) || !num(f[4], frames, 2, 100000) || frames != std::floor(frames)) return fail("clip: fps / frames");
            c.frames = static_cast<unsigned>(frames);
            if (f[5] == "rest") c.end = End::rest; else if (f[5] == "hold") c.end = End::hold; else if (f[5] == "add") c.end = End::add;
            else if (f[5] == "addloop") c.end = End::addloop; else if (f[5] == "loop") c.end = End::loop; else return fail("clip: end rest|hold|add|addloop|loop");
            c.body = f[6]; g.clips.push_back(std::move(c)); clip = &g.clips.back(); track = nullptr; continue;
        }
        if (k == "track") {
            if (!clip) return fail("track before clip"); if (!closeTrack()) return fail("track frame count");
            if (f.size() != 3 || f[1].empty() || f[2].empty()) return fail("track: 3 fields");
            Track t; t.node = f[1];
            for (const auto& o : clip->tracks) if (o.node == t.node) return fail("track: duplicate node");
            for (char c : f[2]) { if (c == 't') t.hasT = true; else if (c == 'q') t.hasQ = true; else if (c == 's') t.hasS = true; else if (c == 'v') t.hasV = true; else return fail("track: channels t q s v"); }
            clip->tracks.push_back(std::move(t)); track = &clip->tracks.back(); continue;
        }
        if (k == "k") {
            if (!track) return fail("k before track");
            const std::size_t want = 1 + (track->hasT ? 3 : 0) + (track->hasQ ? 4 : 0) + (track->hasS ? 1 : 0) + (track->hasV ? 1 : 0);
            if (f.size() != want) return fail("k: field count");
            std::size_t i = 1; float v = 0;
            if ((track->hasT ? track->t.size() : track->hasQ ? track->q.size() : track->hasS ? track->s.size() : track->v.size()) >= clip->frames) return fail("k: more lines than frames");
            if (track->hasT) { std::array<float, 3> a{}; for (auto& x : a) { if (!num(f[i++], x)) return fail("k: number"); } track->t.push_back(a); }
            if (track->hasQ) {
                std::array<float, 4> a{}; for (auto& x : a) { if (!num(f[i++], x, -2, 2)) return fail("k: quaternion"); }
                const float n = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2] + a[3] * a[3]);
                if (n < 0.9f || n > 1.1f) return fail("k: quaternion not unit");
                for (auto& x : a) x /= n; track->q.push_back(a);
            }
            if (track->hasS) { if (!num(f[i++], v, 0, 100)) return fail("k: scale"); track->s.push_back(v); }
            if (track->hasV) { if (f[i] != "0" && f[i] != "1") return fail("k: visible 0|1"); track->v.push_back(f[i++] == "1"); }
            continue;
        }
        return fail("unknown line kind");
    }
    if (!header) return fail("empty file");
    if (!haveGun) return fail("no gun line");
    if (clip && !closeTrack()) return fail("track frame count");
    if (g.clips.empty()) return fail("no clips");
    for (const auto& t : g.triggers) if (!g.clip(t.view, t.clip)) { r.error = "trigger: unknown clip " + t.clip; r.line = 0; r.gun.reset(); return r; }
    r.gun = std::move(g); return r;
}

// --------------------------------------------------------------------------------------------------------------- library
// All files under <dir> (recursively, *.txt) are loaded; each pack keeps its own sub-folder, so packs never share a file.
struct Library {
    std::vector<Gun> guns; std::vector<std::string> errors;
    unsigned loadDirectory(const std::filesystem::path& dir) {
        std::error_code ec; unsigned n = 0;
        if (!std::filesystem::is_directory(dir, ec)) return 0;
        std::vector<std::filesystem::path> files;
        for (auto it = std::filesystem::recursive_directory_iterator(dir, ec); !ec && it != std::filesystem::recursive_directory_iterator(); it.increment(ec))
            if (it->is_regular_file(ec)) { auto x = it->path().extension().wstring();   // wide compare
                std::transform(x.begin(), x.end(), x.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); }); if (x == L".txt") files.push_back(it->path()); }
        std::sort(files.begin(), files.end());                       // stable order -> stable "first one wins"
        const auto read = [](const std::filesystem::path& p) {   // one file, no shared state
            std::ifstream in(p, std::ios::binary); std::string text;   // read in one piece
            if (in) { in.seekg(0, std::ios::end); const auto size = in.tellg(); in.seekg(0, std::ios::beg);
                if (size > 0) { text.resize(static_cast<std::size_t>(size)); in.read(text.data(), size); text.resize(static_cast<std::size_t>(in.gcount())); } }
            if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);   // a UTF-8 BOM
            return parse(text);
        };
        std::vector<ParseResult> parsed(files.size()); std::atomic_size_t index{0};
        const auto work = [&] { for (std::size_t i; (i = index.fetch_add(1)) < files.size();) parsed[i] = read(files[i]); };
        {
            std::vector<std::future<void>> workers;
            const auto threads = std::min<std::size_t>({files.size(), std::max(1u, std::thread::hardware_concurrency()), 8});
            for (std::size_t i = 1; i < threads; ++i) workers.push_back(std::async(std::launch::async, work));
            work(); for (auto& w : workers) w.get();
        }
        for (std::size_t i = 0; i < files.size(); ++i) {   // sorted order
            const auto u8 = files[i].u8string();
            if (add(std::move(parsed[i]), std::string(u8.begin(), u8.end()))) ++n;
        }
        return n;
    }
    bool add(ParseResult r, const std::string& where = {}) {
        if (!r.gun) { errors.push_back(where + ":" + std::to_string(r.line) + ": " + r.error); return false; }
        for (const auto& g : guns) if (same(g, *r.gun)) { errors.push_back(where + ": duplicate gun " + r.gun->id); return false; }
        guns.push_back(std::move(*r.gun)); return true;
    }
    // plugin file name + local form id (load-order independent), or EditorID when the data names one.
    [[nodiscard]] const Gun* find(std::string_view plugin, std::uint32_t localFormId, std::string_view editorId = {}) const {
        const auto p = lower(plugin), e = lower(editorId);
        for (const auto& g : guns) if (g.plugin == p && ((g.formId && g.formId == (localFormId & 0xFFFFFF)) || (!g.editorId.empty() && g.editorId == e))) return &g;
        return nullptr;
    }
private:
    static bool same(const Gun& a, const Gun& b) {
        if ((a.pack == "Haze_Arsenal") != (b.pack == "Haze_Arsenal")) return false;   // the core's own file never shuts out a pack's file of that gun
        return a.plugin == b.plugin && ((a.formId && a.formId == b.formId) || (!a.editorId.empty() && a.editorId == b.editorId));
    }
};

// -------------------------------------------------------------------------------------------------------------- sampling
inline std::array<float, 4> nlerp(std::array<float, 4> a, std::array<float, 4> b, float w) {
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (d < 0) for (auto& x : b) x = -x;
    std::array<float, 4> o{}; float n = 0;
    for (int i = 0; i < 4; ++i) { o[i] = a[i] + (b[i] - a[i]) * w; n += o[i] * o[i]; }
    n = std::sqrt(n); if (n > 0) for (auto& x : o) x /= n; return o;
}
// Pose of one track at clip time 'time' (seconds). Channels the track does not carry keep the rest value.
inline Pose sample(const Clip& clip, const Track& tr, float time, const Pose& rest) {
    Pose p = rest; if (clip.frames < 2) return p;                         // the parser guarantees >= 2 frames
    const float x = std::clamp(time * clip.fps, 0.0f, static_cast<float>(clip.frames - 1));
    const unsigned i = std::min(static_cast<unsigned>(x), clip.frames - 2), j = i + 1;
    const float w = x - static_cast<float>(i);
    if (tr.hasT) for (int k = 0; k < 3; ++k) p.t[k] = tr.t[i][k] + (tr.t[j][k] - tr.t[i][k]) * w;
    if (tr.hasQ) p.q = nlerp(tr.q[i], tr.q[j], w);
    if (tr.hasS) p.s = tr.s[i] + (tr.s[j] - tr.s[i]) * w;
    if (tr.hasV) p.visible = tr.v[w < 0.5f ? i : j] != 0;                  // step channel: nearest frame
    p.hasVisible = tr.hasV;
    return p;
}

// ------------------------------------------------------------------------------------------------------------- playback
// Event names: the graph delivers annotation "HazePartMotion.<clip>" either as tag "hazepartmotion" + payload "<clip>"
// or as the whole text in the tag (Haze lower-cases tags). Both forms are accepted.
inline constexpr std::string_view eventName = "hazepartmotion";
inline std::optional<std::string> clipFromEvent(std::string_view tag, std::string_view payload = {}) {
    const auto t = lower(tag);
    if (t == eventName) { if (payload.empty()) return std::nullopt; return lower(payload); }
    if (t.size() > eventName.size() + 1 && t.compare(0, eventName.size(), eventName) == 0 && t[eventName.size()] == '.') return t.substr(eventName.size() + 1);
    return std::nullopt;
}

// Binder: the engine side for one weapon model. find() returns a handle for a node name (or nullopt), rest() the node's
// pose as loaded (read once at bind), set() writes a pose, alive() says whether the model still exists.
// delta (additive) on top of the current animated pose: t = cur.t + d.t, q = cur.q * d.q, s = cur.s * d.s
inline Pose compose(const Pose& cur, const Pose& d) {
    Pose o = cur;
    for (int k = 0; k < 3; ++k) o.t[k] = cur.t[k] + d.t[k];
    const auto& a = cur.q; const auto& b = d.q;
    o.q = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
           a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    o.s = cur.s * d.s; o.visible = cur.visible && d.visible; o.hasVisible = d.hasVisible; return o;
}
template <class B> concept LayerBinder = requires(B b, int h) { { b.current(h) } -> std::convertible_to<Pose>; };
template <class B> concept Binder = requires(B b, std::string_view n, int h, const Pose& p) {
    { b.find(n) } -> std::convertible_to<std::optional<int>>;
    { b.rest(h) } -> std::convertible_to<Pose>;
    b.set(h, p);
};

// One weapon model (one view) playing at most one clip. State only; the caller owns timing and threads.
//  - bindings: node name -> (handle, rest pose read the first time the node is found in this model)
//  - drive:    for each track of the current clip, the binding index (or -1 when the model lacks that node)
class Player {
public:
    struct Binding { std::string node; int handle = 0; Pose rest; bool visibility = false; };   // visibility: a v track drove it
    // A new model (3D rebuilt, part-model clone swapped in): forget the old handles, keep playing on the new model.
    // If the old model still exists, call interrupt() on it first.
    template <Binder B> void bind(const Gun* gun_, B& binder) {
        if (gun_ != gun) { clip = nullptr; finished = false; time = 0; }
        gun = gun_; bindings.clear(); drive.clear();
        if (clip) { link(binder); apply(binder); }
    }
    // Start (or restart from 0 - the way an insert loop repeats) a clip by id. Unknown ids are ignored.
    // a clip none of whose nodes exists on this model does not start (false) and leaves
    // the current clip playing - before, it "started" and wrote nothing.
    // (v14 A3): keep = the nodes the new clip does not drive stay where they are (a held bolt) and go back to rest
    // with this clip (end = rest, interrupt) or at the next ordinary start.
    // cueOnly - the clip may start with no bound node (its CUE sounds still need its time).
    template <Binder B> bool start(View view, std::string_view id, float rate, B& binder, bool keep = false, bool cueOnly = false) {
        if (!gun) return false;
        const auto* c = gun->clip(view, lower(id)); if (!c) return false;
        bool any = false;
        for (const auto& t : c->tracks) { if (binding(t.node) >= 0) { any = true; continue; }
            if (auto h = binder.find(t.node)) { bindings.push_back({t.node, *h, binder.rest(*h)}); any = true; } }
        if (!any && !cueOnly) return false;
        if (clip && !additive()) for (int b : unusedBy(*c)) { if (keep) kept.push_back(b); else binder.set(bindings[b].handle, restOf(bindings[b])); }   // nodes the new clip leaves alone
        if (!keep) { for (int b : kept) if (!uses(*c, b)) binder.set(bindings[b].handle, restOf(bindings[b])); kept.clear(); }
        clip = c; time = 0; speed = rate > 0 && std::isfinite(rate) ? rate : 1.0f; finished = false;
        link(binder); apply(binder); return true;
    }
    // Advance by dt seconds of game time (dt = 0 while paused). Returns true while a clip is playing or holding.
    template <Binder B> bool update(float dt, B& binder) {
        if (!clip) return false;
        if (!finished) {
            time += std::max(0.0f, dt) * speed;
            const float dur = clip->duration();
            if ((clip->end == End::addloop || clip->end == End::loop) && dur > 0) { while (time >= dur) time -= dur; }   // loop
            else if (time >= dur) { time = dur; finished = true; }
            if (finished && clip->end == End::add) { clip = nullptr; finished = false; drive.clear(); return false; }   // layer done
            apply(binder);
            if (finished && clip->end == End::rest) { restoreDriven(binder); clip = nullptr; finished = false; return false; }
        } else if (additive()) apply(binder);
        return clip != nullptr;
    }
    // Weapon swap, sheathe, death, view change, load: every node this player moved goes back to rest, now.
    template <Binder B> void interrupt(B& binder) { if (!additive()) restoreDriven(binder); else drive.clear(); clip = nullptr; finished = false; time = 0; }
    // stop where it is - no more time, the nodes keep this pose (like a hold end) until the next start / interrupt.
    void freeze() { if (clip && !additive()) finished = true; }
    // the playing clip from `at` seconds (a spin clip resumed part way); a loop wraps.
    template <Binder B> void seek(float at, B& binder) {
        if (!clip || !std::isfinite(at) || at <= 0) return;
        const float dur = clip->duration();
        if ((clip->end == End::loop || clip->end == End::addloop) && dur > 0) at = std::fmod(at, dur);
        time = std::min(at, dur); finished = false; apply(binder);
    }
    [[nodiscard]] bool additive() const { return clip && (clip->end == End::add || clip->end == End::addloop); }
    [[nodiscard]] bool playing() const { return clip && !finished; }
    [[nodiscard]] bool holding() const { return clip && finished; }
    [[nodiscard]] const Clip* current() const { return clip; }
    [[nodiscard]] float clipTime() const { return time; }
    [[nodiscard]] std::size_t drivenCount() const { std::size_t n = 0; for (int d : drive) n += d >= 0; return n; }
    // does the current clip drive a node whose binder handle satisfies f?
    template <class F> [[nodiscard]] bool anyDriven(F f) const { for (int d : drive) if (d >= 0 && f(bindings[d].handle)) return true; return false; }
private:
    int binding(std::string_view node) const { for (std::size_t i = 0; i < bindings.size(); ++i) if (bindings[i].node == node) return static_cast<int>(i); return -1; }
    template <Binder B> void link(B& binder) {
        drive.assign(clip->tracks.size(), -1);
        for (std::size_t k = 0; k < clip->tracks.size(); ++k) {
            const auto& node = clip->tracks[k].node; int b = binding(node);
            if (b < 0) if (auto h = binder.find(node)) { bindings.push_back({node, *h, binder.rest(*h)}); b = static_cast<int>(bindings.size() - 1); }
            drive[k] = b;
        }
    }
    static Pose restOf(const Binding& b) { Pose r = b.rest; r.hasVisible = b.visibility; return r; }
    template <Binder B> void apply(B& binder) {
        const bool layer = additive();
        for (std::size_t k = 0; k < drive.size(); ++k) if (drive[k] >= 0) {
            if (clip->tracks[k].hasV) bindings[drive[k]].visibility = true;
            const auto& b = bindings[drive[k]];
            if (layer) {
                if constexpr (LayerBinder<B>) binder.set(b.handle, compose(binder.current(b.handle), sample(*clip, clip->tracks[k], time, Pose{})));
            } else binder.set(b.handle, sample(*clip, clip->tracks[k], time, b.rest));
        }
    }
    std::vector<int> unusedBy(const Clip& next) const {
        std::vector<int> out;
        for (int d : drive) if (d >= 0) {
            bool used = false; for (const auto& t : next.tracks) if (t.node == bindings[d].node) { used = true; break; }
            if (!used) out.push_back(d);
        }
        return out;
    }
    template <Binder B> void restoreDriven(B& binder) {
        for (int d : drive) if (d >= 0) binder.set(bindings[d].handle, restOf(bindings[d]));
        for (int k : kept) if (std::find(drive.begin(), drive.end(), k) == drive.end()) binder.set(bindings[k].handle, restOf(bindings[k]));
        drive.clear(); kept.clear();
    }
    bool uses(const Clip& c, int b) const { for (const auto& t : c.tracks) if (t.node == bindings[b].node) return true; return false; }
    const Gun* gun = nullptr; const Clip* clip = nullptr;
    float time = 0, speed = 1; bool finished = false;
    std::vector<Binding> bindings; std::vector<int> drive;
    std::vector<int> kept;   // bindings a keep start left at their pose
};

// is a sound cue at `at` seconds due in this frame? from = the clip time checked last frame
// (-1 = the clip started since), to = its time now; wrapped = an addloop clip passed its end (tail, then head).
// Each cue plays once per pass; a clip that stopped (cancel, swap, view change) is never checked again.
inline bool cueDue(float from, float to, bool wrapped, float at) { return wrapped ? at > from || at <= to : at > from && at <= to; }
// who a track's node is, as the core binder found it.
//  weaponModel   found in the view's weapon model (look clones, base model) or under the actor but inside the weapon root
//  ancestor      found under the actor and an ancestor of the view's weapon root (spine / arm / hand / Weapon bone)
//  skeleton      found under the actor, a node named "NPC ..." (a skeleton bone, e.g. NPC COM, NPC L Hand)
//  holdsMagazine the node holds a MAGPIECE shape of a magazine-haze gun
// The magazine guard applies to weapon-model nodes only; a body bone above the gun (which holds the gun and so its
// magazine) is a body layer node. Anything else under the actor (an IED copy, another weapon) is refused.
enum class TrackOwner : std::uint8_t { part, body, magazine, refused };
inline TrackOwner trackOwner(bool weaponModel, bool ancestor, bool skeleton, bool holdsMagazine) {
    if (weaponModel) return holdsMagazine ? TrackOwner::magazine : TrackOwner::part;
    return ancestor || skeleton ? TrackOwner::body : TrackOwner::refused;
}
// The player a clip belongs to: 1 = the body layer player (add / addloop), 0 = the part clip player (rest / hold).
inline std::size_t layerOf(const Clip& c) { return c.end == End::add || c.end == End::addloop ? 1 : 0; }

}  // namespace hazePartMotion
