// unit tests for the gun part motion player (src/PartMotion.h).
// HAZE_PART_MOTION_SAMPLE (optional): path of the generated Example Lever data file, checked against the known motion.
#include "../src/PartMotion.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>

using namespace hazePartMotion;

static bool near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }
static float angleDeg(const std::array<float, 4>& q) { return 2.0f * std::acos(std::min(1.0f, std::fabs(q[3]))) * 57.29578f; }
static std::array<float, 4> qx(float deg) { const float h = deg * 3.14159265f / 360.0f; return {std::sin(h), 0, 0, std::cos(h)}; }
static std::string kq(std::array<float, 4> q) { char b[128]; std::snprintf(b, sizeof b, "%.6f|%.6f|%.6f|%.6f", q[0], q[1], q[2], q[3]); return b; }

// A weapon model of named nodes. Records every write so tests can see what the player did.
struct FakeModel {
    std::map<std::string, Pose> nodes; std::map<int, std::string> byHandle; std::map<std::string, int> handles; int writes = 0;
    explicit FakeModel(std::initializer_list<std::pair<const char*, Pose>> list) {
        int h = 1; for (auto& [n, p] : list) { nodes[n] = p; handles[n] = h; byHandle[h++] = n; }
    }
    std::optional<int> find(std::string_view n) const { auto it = handles.find(std::string(n)); if (it == handles.end()) return std::nullopt; return it->second; }
    Pose rest(int h) const { return nodes.at(byHandle.at(h)); }
    void set(int h, const Pose& p) { nodes[byHandle.at(h)] = p; ++writes; }
    const Pose& operator[](const char* n) const { return nodes.at(n); }
};
static_assert(Binder<FakeModel>);

// lever: 0 -> 60 deg -> 0 over 4 frames at 10 fps; bolt: back 4 units and forward
static const char* leverText =
    "HazePartMotion|1\n"
    "# test gun\n"
    "gun|TestPack|Lever|TestPack.esp|0x000801|-|Test\\lever.nif|haze\n"
    "clip|3p|cycle|10|5|rest|cycle.hkx\n"
    "track|WeaponTrigger|q\n";

static std::string leverFile() {
    std::string s = leverText;
    for (float a : {0.f, 30.f, 60.f, 30.f, 0.f}) s += "k|" + kq(qx(a)) + "\n";
    s += "track|WeaponBolt|t\n";
    for (float y : {10.f, 8.f, 6.f, 8.f, 10.f}) { char b[64]; std::snprintf(b, sizeof b, "k|0|%.3f|1\n", y); s += b; }
    s += "clip|3p|insert|10|3|hold|insert.hkx\ntrack|WeaponExtra3|q\n";
    for (float a : {0.f, 20.f, 10.f}) s += "k|" + kq(qx(a)) + "\n";
    s += "clip|1p|cycle|20|3|rest|cycle1p.hkx\ntrack|WeaponTrigger|q\n";
    for (float a : {0.f, 50.f, 0.f}) s += "k|" + kq(qx(a)) + "\n";
    return s;
}

static void parsing() {
    auto r = parse(leverFile());
    assert(r.gun && r.error.empty());
    const Gun& g = *r.gun;
    assert(g.pack == "TestPack" && g.plugin == "testpack.esp" && g.formId == 0x801 && g.editorId.empty() && g.magazine == Magazine::haze);
    assert(g.clips.size() == 3 && g.clip(View::third, "CYCLE") == nullptr && g.clip(View::third, "cycle"));
    assert(g.clip(View::first, "cycle") && g.clip(View::first, "cycle")->fps == 20);
    assert(near(g.clip(View::third, "cycle")->duration(), 0.4f));
    // every malformed file is rejected whole
    auto bad = [](std::string text, const char* why) { auto r = parse(text); if (r.gun) { std::printf("accepted: %s\n", why); assert(false); } };
    bad("", "empty");
    bad("HazePartMotion|2\n", "version");
    bad("HazePartMotion|1\nclip|3p|a|10|2|rest|x\n", "clip before gun");
    bad("HazePartMotion|1\ngun|P|I|p.esp|0|-|m.nif|haze\nclip|3p|a|10|2|rest|x\n", "no form id and no EditorID");
    bad("HazePartMotion|1\ngun|P|I|p.esp|0x1|-|m.nif|wrong\nclip|3p|a|10|2|rest|x\n", "magazine mode");
    bad("HazePartMotion|1\ngun|P|I|p.esp|0x1|-|m.nif|haze\n", "no clips");
    bad("HazePartMotion|1\ngun|P|I|p.esp|0x1|-|m.nif|haze\nclip|3p|a|10|2|rest|x\ntrack|N|t\nk|0|0|0\n", "too few frames");
    bad("HazePartMotion|1\ngun|P|I|p.esp|0x1|-|m.nif|haze\nclip|3p|a|10|2|rest|x\ntrack|N|t\nk|0|0|0\nk|0|0|0\nk|0|0|0\n", "too many frames");
    bad("HazePartMotion|1\ngun|P|I|p.esp|0x1|-|m.nif|haze\nclip|3p|a|10|2|rest|x\ntrack|N|q\nk|0|0|0|0.5\nk|0|0|0|1\n", "not unit quaternion");
    bad("HazePartMotion|1\ngun|P|I|p.esp|0x1|-|m.nif|haze\nclip|3p|a|10|2|rest|x\ntrack|N|x\n", "unknown channel");
    bad("HazePartMotion|1\ngun|P|I|p.esp|0x1|-|m.nif|haze\nclip|3p|a|10|2|rest|x\ntrack|N|t\nk|0|nan|0\nk|0|0|0\n", "nan");
    bad("HazePartMotion|1\ngun|P|I|p.esp|0x1|-|m.nif|haze\nclip|3p|a|10|2|rest|x\ntrack|N|t\nk|0|0|0\nk|0|0|0\nclip|3p|A|10|2|rest|x\ntrack|N|t\nk|0|0|0\nk|0|0|0\n", "duplicate clip (case)");
    bad("HazePartMotion|1\ngun|P|I|p.esp|0x1|-|m.nif|haze\nclip|3p|a|10|2|rest|x\ntrack|N|t\nk|0|0|0\nk|0|0|0\ntrack|N|t\n", "duplicate node");
    bad("HazePartMotion|1\ngun|P|I|p.esp|0x1|-|m.nif|haze\nclip|3p|a|10|2|rest|x\ntrack|N|v\nk|2\nk|1\n", "visible not 0/1");
    auto r2 = parse("HazePartMotion|1\ngun|P|I|p.esp|0x1|-|m.nif|haze\nclip|3p|a|10|2|rest|x\ntrack|N|t\nk|0|0|0\n");
    assert(!r2.gun && r2.line > 0 && !r2.error.empty());   // the first error and its line are reported
}

static void library() {
    Library lib;
    assert(lib.add(parse(leverFile()), "a"));
    assert(!lib.add(parse(leverFile()), "b") && lib.errors.size() == 1);    // same gun twice: second rejected
    assert(lib.find("TESTPACK.ESP", 0xFE000801) == &lib.guns[0]);           // light-plugin / load-order prefix ignored
    assert(!lib.find("other.esp", 0x801));
    auto byEditor = parse("HazePartMotion|1\ngun|P|Ed|p.esp|0|Haze_Gun|m.nif|tracks\nclip|3p|a|10|2|rest|x\ntrack|N|t\nk|0|0|0\nk|0|0|0\n");
    assert(byEditor.gun && byEditor.gun->magazine == Magazine::tracks);
    assert(lib.add(std::move(byEditor)));
    assert(lib.find("p.esp", 0x123, "HAZE_gun") && !lib.find("p.esp", 0x123, "nope"));
    // a directory with two packs, each in its own folder; a broken file does not stop the others
    const auto dir = std::filesystem::temp_directory_path() / "haze_part_motion_test";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir / "PackA"); std::filesystem::create_directories(dir / "PackB");
    { std::ofstream(dir / "PackA" / "lever.txt", std::ios::binary) << leverFile(); }
    { std::ofstream(dir / "PackB" / "m4.txt", std::ios::binary) << "HazePartMotion|1\ngun|PackB|M4|packb.esp|0x10|-|m4.nif|haze\nclip|3p|charge|10|2|rest|x\ntrack|ChargingHandle|t\nk|0|0|0\nk|0|-3|0\n"; }
    { std::ofstream(dir / "PackB" / "broken.txt", std::ios::binary) << "HazePartMotion|1\nnonsense\n"; }
    { std::ofstream(dir / "PackB" / "readme.md", std::ios::binary) << "not data"; }
    Library d; assert(d.loadDirectory(dir) == 2 && d.errors.size() == 1 && d.find("packb.esp", 0x10) && d.find("testpack.esp", 0x801));
    std::filesystem::remove_all(dir);
    Library none; assert(none.loadDirectory(dir) == 0 && none.errors.empty());   // missing folder: inert
}

static void sampling() {
    const Gun g = *parse(leverFile()).gun; const Clip& c = *g.clip(View::third, "cycle");
    const Track& lever = c.tracks[0]; const Track& bolt = c.tracks[1];
    Pose rest; rest.t = {1, 2, 3}; rest.s = 0.5f;
    assert(near(angleDeg(sample(c, lever, 0, rest).q), 0));
    assert(near(angleDeg(sample(c, lever, 0.2f, rest).q), 60, 0.05f));
    assert(near(angleDeg(sample(c, lever, 0.15f, rest).q), 45, 0.6f));            // between keys (nlerp)
    assert(near(angleDeg(sample(c, lever, 9.0f, rest).q), 0));                     // clamped past the end
    assert(near(angleDeg(sample(c, lever, -1.0f, rest).q), 0));                    // clamped before the start
    const Pose p = sample(c, lever, 0.1f, rest);
    assert(p.t == rest.t && p.s == 0.5f && p.visible);                             // channels not in the track keep rest
    assert(near(sample(c, bolt, 0.05f, rest).t[1], 9));                            // linear translation
    // quaternion sign flip between keys still takes the short way
    Clip c2; c2.fps = 1; c2.frames = 2; Track t; t.node = "N"; t.hasQ = true; auto a = qx(10), b = qx(30); for (auto& x : b) x = -x; t.q = {a, b};
    assert(near(angleDeg(sample(c2, t, 0.5f, rest).q), 20, 0.2f));
    // visibility is a step channel
    Track v; v.node = "Round"; v.hasV = true; v.v = {0, 1};
    assert(!sample(c2, v, 0.4f, rest).visible && sample(c2, v, 0.6f, rest).visible);
    assert(sample(c2, v, 0.4f, rest).hasVisible && !p.hasVisible);   // only a v track sets the culling
}

static void playback() {
    const Gun g = *parse(leverFile()).gun;
    Pose leverRest; leverRest.t = {0, 9.4f, -0.6f};
    Pose boltRest; boltRest.t = {0, 10, 1};
    FakeModel m{{"WeaponTrigger", leverRest}, {"WeaponBolt", boltRest}, {"WeaponExtra3", Pose{}}, {"Receiver", Pose{}}};
    Player pl; pl.bind(&g, m);
    assert(!pl.start(View::third, "nope", 1, m));                                  // unknown clip: ignored
    assert(m.writes == 0);
    assert(pl.start(View::third, "Cycle", 1, m) && pl.playing() && pl.drivenCount() == 2);
    assert(near(angleDeg(m["WeaponTrigger"].q), 0) && m["WeaponTrigger"].t == leverRest.t);   // rest translation kept (q-only track)
    pl.update(0.1f, m); assert(near(angleDeg(m["WeaponTrigger"].q), 30, 0.05f) && near(m["WeaponBolt"].t[1], 8));
    pl.update(0.0f, m); assert(near(angleDeg(m["WeaponTrigger"].q), 30, 0.05f));                  // paused: no change
    pl.update(0.1f, m); assert(near(angleDeg(m["WeaponTrigger"].q), 60, 0.05f));
    const bool still = pl.update(0.5f, m);                                                         // past the end, end = rest
    assert(!still && !pl.playing() && !pl.current());
    assert(near(angleDeg(m["WeaponTrigger"].q), 0) && m["WeaponBolt"].t == boltRest.t);          // back to the NIF pose
    // rate: 2x reaches the peak in half the time
    assert(pl.start(View::third, "cycle", 2, m)); pl.update(0.1f, m); assert(near(angleDeg(m["WeaponTrigger"].q), 60, 0.05f));
    // interrupt in the middle: everything back to rest at once
    pl.interrupt(m); assert(near(angleDeg(m["WeaponTrigger"].q), 0) && m["WeaponBolt"].t == boltRest.t && !pl.current());
    // hold clip: last value stays; restart = insert loop repeat from 0
    assert(pl.start(View::third, "insert", 1, m)); pl.update(1.0f, m);
    assert(pl.holding() && near(angleDeg(m["WeaponExtra3"].q), 10, 0.05f));
    assert(pl.start(View::third, "insert", 1, m) && pl.playing() && near(angleDeg(m["WeaponExtra3"].q), 0));
    pl.update(0.1f, m); assert(near(angleDeg(m["WeaponExtra3"].q), 20, 0.05f));
    // switching clip: nodes the new clip does not drive go back to rest, shared ones continue
    assert(pl.start(View::third, "cycle", 1, m)); assert(near(angleDeg(m["WeaponExtra3"].q), 0));
    // (v14 A3): a keep start leaves the undriven node where it is (bolt held open) until the clip ends
    pl.interrupt(m); assert(pl.start(View::third, "insert", 1, m)); pl.update(1.0f, m); assert(near(angleDeg(m["WeaponExtra3"].q), 10, 0.05f));
    assert(pl.start(View::third, "cycle", 1, m, true) && near(angleDeg(m["WeaponExtra3"].q), 10, 0.05f));
    pl.update(0.1f, m); assert(near(angleDeg(m["WeaponExtra3"].q), 10, 0.05f));
    pl.update(1.0f, m); assert(!pl.current() && near(angleDeg(m["WeaponExtra3"].q), 0));          // ended: back to rest
    assert(pl.start(View::third, "insert", 1, m)); pl.update(1.0f, m);
    assert(pl.start(View::third, "cycle", 1, m, true)); pl.interrupt(m); assert(near(angleDeg(m["WeaponExtra3"].q), 0));   // interrupt too
    // 1st-person clips are separate data
    pl.interrupt(m); assert(pl.start(View::first, "cycle", 1, m)); pl.update(0.05f, m); assert(near(angleDeg(m["WeaponTrigger"].q), 50, 0.05f));
    pl.interrupt(m);
    // freeze - an end = rest clip stops where it is and keeps that pose until the next start
    assert(pl.start(View::third, "cycle", 1, m)); pl.update(0.1f, m); pl.freeze();
    assert(pl.holding() && !pl.playing()); pl.update(1.0f, m); assert(pl.current() && near(angleDeg(m["WeaponTrigger"].q), 30, 0.05f));
    assert(pl.start(View::third, "insert", 1, m) && near(angleDeg(m["WeaponTrigger"].q), 0));   // the next clip: undriven nodes to rest
    pl.interrupt(m);
    // a model without some nodes: only the present ones are driven
    FakeModel bare{{"WeaponTrigger", leverRest}};
    Player p2; p2.bind(&g, bare); assert(p2.start(View::third, "cycle", 1, bare) && p2.drivenCount() == 1);
    p2.update(0.2f, bare); assert(near(angleDeg(bare["WeaponTrigger"].q), 60, 0.05f));
    // the 3D is rebuilt mid-clip (e.g. a part model swapped in): continue on the new model at the same time
    FakeModel rebuilt{{"WeaponTrigger", leverRest}, {"WeaponBolt", boltRest}};
    p2.bind(&g, rebuilt); assert(p2.playing() && p2.drivenCount() == 2 && near(angleDeg(rebuilt["WeaponTrigger"].q), 60, 0.05f));
    p2.update(1.0f, rebuilt); assert(near(angleDeg(rebuilt["WeaponTrigger"].q), 0) && rebuilt["WeaponBolt"].t == boltRest.t);
    // another gun bound: the old clip is dropped
    const Gun other = *parse("HazePartMotion|1\ngun|P|O|p.esp|0x2|-|m.nif|haze\nclip|3p|a|10|2|rest|x\ntrack|N|t\nk|0|0|0\nk|0|1|0\n").gun;
    assert(p2.start(View::third, "cycle", 1, rebuilt)); p2.bind(&other, rebuilt); assert(!p2.current());
    Player none; assert(!none.start(View::third, "cycle", 1, m) && !none.update(0.1f, m));      // nothing bound: inert
}

static void events() {
    assert(clipFromEvent("HazePartMotion", "Lever_Cycle") == std::optional<std::string>("lever_cycle"));
    assert(clipFromEvent("hazepartmotion.reload_insert") == std::optional<std::string>("reload_insert"));
    assert(clipFromEvent("HAZEPARTMOTION.Fire") == std::optional<std::string>("fire"));
    assert(!clipFromEvent("hazepartmotion"));                  // no payload: nothing to play
    assert(!clipFromEvent("hazepartmotion."));
    assert(!clipFromEvent("hazepartmotionx.fire"));
    assert(!clipFromEvent("SoundPlay", "x") && !clipFromEvent("reloadStop"));
}

// a gun with other mechanics: only data differs (charging handle, dust cover that opens and a round that appears)
static void otherMechanics() {
    std::string s = "HazePartMotion|1\ngun|PackB|M4|packb.esp|0x10|-|m4.nif|haze\nclip|3p|charge|10|3|rest|charge.hkx\n"
                    "track|ChargingHandle|t\nk|0|0|0\nk|0|-5|0\nk|0|0|0\n"
                    "track|DustCover|qv\nk|" + kq(qx(0)) + "|1\nk|" + kq(qx(90)) + "|1\nk|" + kq(qx(90)) + "|0\n";
    const Gun g = *parse(s).gun;
    FakeModel m{{"ChargingHandle", Pose{}}, {"DustCover", Pose{}}};
    Player p; p.bind(&g, m); assert(p.start(View::third, "charge", 1, m));
    p.update(0.1f, m); assert(near(m["ChargingHandle"].t[1], -5) && near(angleDeg(m["DustCover"].q), 90, 0.05f) && m["DustCover"].visible);
    p.update(0.1f, m); assert(!p.current() && m["ChargingHandle"].t[1] == 0 && m["DustCover"].visible);   // rest restores visibility too
}

// additive layers on a body bone: the animation sets the bone every frame, the layer adds on top
struct AnimatedModel : FakeModel {
    using FakeModel::FakeModel;
    Pose current(int h) const { return nodes.at(byHandle.at(h)); }
};
static_assert(LayerBinder<AnimatedModel> && !LayerBinder<FakeModel>);
static void layers() {
    std::string s = "HazePartMotion|1\ngun|P|L|p.esp|0x5|-|m.nif|haze\n"
                    "clip|1p|land|10|3|add|-\ntrack|NPC COM [COM ]|tq\n"
                    "k|0|0|0|" + kq(qx(0)) + "\nk|0|-2|-1|" + kq(qx(4)) + "\nk|0|0|0|" + kq(qx(0)) + "\n"
                    "clip|1p|fall|10|3|addloop|-\ntrack|NPC COM [COM ]|t\nk|0|0|0\nk|0|0|-3\nk|0|0|0\n"
                    "trigger|JumpDown|1p|land\ntrigger|jumpland|1p|land\ntrigger|jumpfall|1p|fall\n";
    auto r = parse(s); if (!r.gun) std::printf("layers: %s\n", r.error.c_str());
    assert(r.gun); const Gun& g = *r.gun;
    assert(g.triggers.size() == 3 && g.triggered("JUMPDOWN", View::first).size() == 1 && g.triggered("jumpdown", View::third).empty());
    assert(!parse("HazePartMotion|1\ngun|P|L|p.esp|0x5|-|m.nif|haze\nclip|1p|a|10|2|add|-\ntrack|N|t\nk|0|0|0\nk|0|1|0\ntrigger|x|1p|missing\n").gun);
    assert(!parse("HazePartMotion|1\ngun|P|L|p.esp|0x5|-|m.nif|haze\nclip|1p|a|10|2|add|-\ntrack|N|t\nk|0|0|0\nk|0|1|0\ntrigger|x|2p|a\n").gun);
    Pose animated; animated.t = {0, 0, 60}; animated.q = qx(10);
    AnimatedModel m{{"NPC COM [COM ]", animated}};
    Player p; p.bind(&g, m);
    const Clip* land = g.triggered("jumpdown", View::first)[0];
    assert(p.start(View::first, land->id, 1, m) && p.additive());
    m.nodes["NPC COM [COM ]"] = animated; p.update(0.1f, m);                         // animation wrote the base, layer adds
    assert(near(m["NPC COM [COM ]"].t[1], -2) && near(m["NPC COM [COM ]"].t[2], 59) && near(angleDeg(m["NPC COM [COM ]"].q), 14, 0.05f));
    m.nodes["NPC COM [COM ]"] = animated; p.update(0.05f, m);
    assert(near(m["NPC COM [COM ]"].t[1], -1) && near(angleDeg(m["NPC COM [COM ]"].q), 12, 0.1f));
    m.nodes["NPC COM [COM ]"] = animated; p.update(1.0f, m);                         // one-shot layer ends: nothing written
    assert(!p.current() && m["NPC COM [COM ]"].t == animated.t);
    // loop: keeps going past its length, until interrupted; interrupt restores nothing (the animation owns the bone)
    assert(p.start(View::first, "fall", 1, m));
    m.nodes["NPC COM [COM ]"] = animated; p.update(0.1f, m); assert(near(m["NPC COM [COM ]"].t[2], 57));
    m.nodes["NPC COM [COM ]"] = animated; p.update(0.2f, m); assert(p.playing() && near(m["NPC COM [COM ]"].t[2], 57));   // 0.3 -> 0.1
    const int writes = m.writes; p.interrupt(m); assert(!p.current() && m.writes == writes);
    // a plain binder (no current()) cannot apply layers: nothing is written, nothing breaks
    FakeModel plain{{"NPC COM [COM ]", animated}}; Player q; q.bind(&g, plain);
    assert(q.start(View::first, "land", 1, plain)); q.update(0.1f, plain); assert(plain.writes == 0);
}

// one shot = a part clip (bolt) and a body layer at the same time, and clip-time cues.
static void shotLayers() {
    std::string s = "HazePartMotion|1\ngun|P|L|p.esp|0x5|-|m.nif|haze\n"
                    "clip|3p|fire|10|3|rest|-\ntrack|WeaponBolt|t\nk|0|0|0\nk|0|-3|0\nk|0|0|0\n"
                    "clip|3p|body|10|3|add|-\ntrack|NPC R UpperArm [RUar]|t\nk|0|0|0\nk|0|-1|0\nk|0|0|0\n"
                    "trigger|HazeShot|3p|fire\ntrigger|hazeshot.hip|3p|body\n";
    auto r = parse(s); if (!r.gun) std::printf("shotLayers: %s\n", r.error.c_str());
    assert(r.gun); const Gun& g = *r.gun;
    assert(g.triggered("hazeshot", View::third).size() == 1 && g.triggered("HAZESHOT.HIP", View::third).size() == 1 && g.triggered("hazeshot.ads", View::third).empty());
    assert(layerOf(*g.clip(View::third, "fire")) == 0 && layerOf(*g.clip(View::third, "body")) == 1);
    Pose arm; arm.t = {5, 5, 5};
    AnimatedModel m{{"WeaponBolt", Pose{}}, {"NPC R UpperArm [RUar]", arm}};
    Player parts, layer; parts.bind(&g, m); layer.bind(&g, m);   // the bridge's two players of one view
    assert(parts.start(View::third, "fire", 1, m) && layer.start(View::third, "body", 1, m));
    m.nodes["NPC R UpperArm [RUar]"] = arm; parts.update(0.1f, m); layer.update(0.1f, m);
    assert(parts.playing() && layer.playing() && near(m["WeaponBolt"].t[1], -3) && near(m["NPC R UpperArm [RUar]"].t[1], 4));   // both at once
    m.nodes["NPC R UpperArm [RUar]"] = arm; parts.update(1.f, m); layer.update(1.f, m);
    assert(!parts.current() && !layer.current() && m["WeaponBolt"].t == Pose{}.t && m["NPC R UpperArm [RUar]"].t == arm.t);   // bolt home, layer off
    // a second shot restarts the part clip from 0 (automatic fire), the layer too
    assert(parts.start(View::third, "fire", 1, m) && parts.clipTime() == 0);
    parts.interrupt(m); assert(!parts.current() && m["WeaponBolt"].t == Pose{}.t);   // cancel / swap: home at once
    // cues: each once per pass, from the start (-1), across frames, at the end, and across an addloop seam
    assert(cueDue(-1, 0, false, 0) && !cueDue(0, .1f, false, 0) && cueDue(0, .1f, false, .1f) && !cueDue(.1f, .1f, false, .1f));
    assert(cueDue(.5f, .6f, false, .55f) && !cueDue(.5f, .6f, false, .7f) && cueDue(.9f, .2f, true, .95f) && cueDue(.9f, .2f, true, .1f) && !cueDue(.9f, .2f, true, .5f));
    float last = -1; unsigned played = 0; const float cueAt = .35f;   // frames of 1/30 s over a 1 s clip: exactly one play
    for (int i = 1; i <= 30; ++i) { const float now = i / 30.f; played += cueDue(last, now, false, cueAt); last = now; }
    assert(played == 1);
}

// a clip that binds nothing does not start; who a node is (magazine guard on the gun only).
static void bindingGuard() {
    std::string s = "HazePartMotion|1\ngun|P|L|p.esp|0x5|-|m.nif|haze\n"
                    "clip|3p|fire|10|3|rest|-\ntrack|WeaponBolt|t\nk|0|0|0\nk|0|-3|0\nk|0|0|0\n"
                    "clip|3p|body|10|3|add|-\ntrack|NPC Spine2 [Spn2]|t\nk|0|0|0\nk|0|-1|0\nk|0|0|0\n";
    auto r = parse(s); assert(r.gun); const Gun& g = *r.gun;
    FakeModel gunOnly{{"WeaponBolt", Pose{}}};                       // a model without the body bone
    Player p; p.bind(&g, gunOnly);
    assert(p.start(View::third, "fire", 1, gunOnly));
    assert(!p.start(View::third, "body", 1, gunOnly) && p.current() && p.current()->id == "fire");   // nothing bound: refused, fire keeps playing
    p.update(0.1f, gunOnly); assert(near(gunOnly["WeaponBolt"].t[1], -3));
    AnimatedModel none{{"Other", Pose{}}}; Player q; q.bind(&g, none);
    assert(!q.start(View::third, "body", 1, none) && !q.current() && none.writes == 0);
    // owner of a node
    using O = TrackOwner;
    assert(trackOwner(true, false, false, false) == O::part && trackOwner(true, false, false, true) == O::magazine);
    assert(trackOwner(false, true, true, false) == O::body);     // NPC Spine2 / NPC R Hand above the gun (holds it and its magazine)
    assert(trackOwner(false, false, true, false) == O::body);    // NPC L Hand (not above the gun)
    assert(trackOwner(false, true, false, false) == O::body);    // the Weapon bone
    assert(trackOwner(false, false, false, false) == O::refused);   // an IED copy / another object under the actor
}

static void sample_file() {
#ifdef HAZE_PART_MOTION_SAMPLE
    std::ifstream in(HAZE_PART_MOTION_SAMPLE, std::ios::binary);
    assert(in && "sample data file");
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    auto r = parse(text); if (!r.gun) std::printf("sample: line %u: %s\n", r.line, r.error.c_str());
    assert(r.gun);
    const Gun& g = *r.gun;
    assert(g.id == "Lever1894" && g.magazine == Magazine::haze && g.editorId == "haze_lever1894");
    for (const char* id : {"lever_cycle", "reload_insert", "reload_end", "fire"}) assert(g.clip(View::third, id));
    const Clip& cyc = *g.clip(View::third, "lever_cycle");
    assert(near(cyc.duration(), 1.833f, 0.01f));
    float lever = 0, hammer = 0, bolt = 0;
    for (const auto& t : cyc.tracks) {
        for (unsigned f = 0; f < cyc.frames; ++f) {
            if (t.node == "WeaponTrigger") lever = std::max(lever, angleDeg(t.q[f]));
            if (t.node == "WeaponExtra1") hammer = std::max(hammer, angleDeg(t.q[f]));
            if (t.node == "WeaponBolt") bolt = std::max(bolt, std::fabs(t.t[f][1] - t.t[0][1]));
        }
    }
    assert(near(lever, 59.6f, 0.5f) && near(hammer, 65.4f, 0.6f) && near(bolt, 4.15f, 0.2f));
    assert(near(g.clip(View::third, "reload_insert")->duration(), 1.07f, 0.01f));                  // user: insert = 1.07 s
    const Clip& fire = *g.clip(View::third, "fire"); const Track* ham = nullptr;
    for (const auto& t : fire.tracks) if (t.node == "WeaponExtra1") ham = &t;
    assert(ham && near(angleDeg(ham->q.front()), 60.3f, 0.5f) && near(angleDeg(ham->q.back()), 0, 0.5f));   // cocked -> falls
    // played through on a model that has the receiver's nodes
    FakeModel m{{"WeaponTrigger", Pose{}}, {"WeaponBolt", Pose{}}, {"WeaponExtra1", Pose{}}, {"WeaponExtra2", Pose{}},
                {"WeaponExtra3", Pose{}}, {"WeaponMagazineChild1", Pose{}}, {"WeaponMagazineChild3", Pose{}}};
    Player p; p.bind(&g, m); assert(p.start(View::third, "lever_cycle", 1, m));
    float peak = 0; for (int i = 0; i < 70; ++i) { p.update(1.0f / 30, m); if (p.current()) peak = std::max(peak, angleDeg(m["WeaponTrigger"].q)); }
    assert(!p.current() && near(peak, 59.6f, 1.0f) && m["WeaponTrigger"].q == Pose{}.q);
    // 1st-person layers: jump / landing / sway on NPC COM, started by engine events
    for (const char* id : {"jump_start", "jump_fall", "jump_land", "after_jiggle", "after_jiggle_sighted"}) {
        const Clip* c = g.clip(View::first, id); assert(c && (c->end == End::add || c->end == End::addloop) && c->tracks.size() == 1 && c->tracks[0].node == "NPC COM [COM ]");
    }
    assert(g.clip(View::first, "jump_fall")->end == End::addloop);
    assert(g.triggered("JumpUp", View::first).size() == 1 && g.triggered("JumpDown", View::first).size() == 1 && g.triggered("JumpUp", View::third).empty());
    float landRot = 0; for (const auto& q : g.clip(View::first, "jump_land")->tracks[0].q) landRot = std::max(landRot, angleDeg(q));
    assert(landRot > 1 && landRot < 10);
    std::printf("sample ok: %zu clips, %zu triggers, lever %.1f deg, hammer %.1f deg, bolt %.2f, landing layer %.1f deg\n", g.clips.size(), g.triggers.size(), lever, hammer, bolt, landRot);
#endif
}

// end loop - a part clip that repeats; seek resumes part way.
static void loops() {
    std::string s = "HazePartMotion|1\ngun|TestPack|Spin|TestPack.esp|0x000802|-|Test\\spin.nif|haze\nclip|1p|spinloop|10|5|loop|-\ntrack|WeaponBolt|q\n";
    for (float a : {0.f, 30.f, 60.f, 90.f, 120.f}) s += "k|" + kq(qx(a)) + "\n";
    auto r = parse(s); assert(r.gun && r.gun->clip(View::first, "spinloop")->end == End::loop && layerOf(*r.gun->clip(View::first, "spinloop")) == 0);
    const Gun g = *r.gun; Pose rest; FakeModel m{{"WeaponBolt", rest}};
    Player pl; pl.bind(&g, m);
    assert(pl.start(View::first, "spinloop", 1, m) && !pl.additive());
    pl.update(.2f, m); assert(near(angleDeg(m["WeaponBolt"].q), 60, .05f));
    pl.update(.3f, m); assert(pl.playing() && near(pl.clipTime(), .1f) && near(angleDeg(m["WeaponBolt"].q), 30, .05f));   // wrapped (0.4 s clip)
    pl.seek(.3f, m); assert(near(pl.clipTime(), .3f) && near(angleDeg(m["WeaponBolt"].q), 90, .05f));
    pl.seek(.9f, m); assert(near(pl.clipTime(), .1f));                                                                       // a loop wraps
    pl.interrupt(m); assert(!pl.playing() && near(angleDeg(m["WeaponBolt"].q), 0));                                          // back to rest
    std::printf("loop clip ok\n");
}

int main() {
    loops();
    parsing(); library(); sampling(); playback(); events(); otherMechanics(); layers(); shotLayers(); bindingGuard(); sample_file();
    std::printf("part_motion: all tests passed\n");
}
