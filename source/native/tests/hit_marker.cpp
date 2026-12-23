// hit marker policy — one marker per shot, head from any pellet, settings, kill window.
#include "../src/HitMarkerPolicy.h"
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <vector>
using namespace hazeHitMarkerPolicy;
static int checks = 0;
static void check(bool ok, const char* what) { ++checks; if (!ok) { std::printf("FAILED %s\n", what); std::exit(1); } }
int main() {
    Settings s;
    check(kind(0, s) == Kind::hit && kind(head, s) == Kind::head && kind(critical, s) == Kind::critical && kind(head | critical, s) == Kind::criticalHead, "four colours");
    s.headshot = false;
    check(kind(head, s) == Kind::hit && kind(head | critical, s) == Kind::critical, "headshot marker off keeps the critical colour");
    // Shotgun: 13 pellets of one shell, one to the head, on different threads -> one entry, head.
    Collector<> c;
    for (int i = 0; i < 13; ++i) c.add(77, 0x1234, i == 9 ? head : 0, false, 1.0 + i * .001);
    check(c.size() == 1, "pellets of one shell merge");
    std::vector<Entry> out;
    c.flush(1.02, .03, [&](const Entry& e) { out.push_back(e); });
    check(out.empty() && c.size() == 1, "not shown before the merge delay");
    c.flush(1.031, .03, [&](const Entry& e) { out.push_back(e); });
    check(out.size() == 1 && out[0].flags == head && c.size() == 0, "shown once with the head flag");
    // Two targets of one shell stay separate entries (each target is checked for hostility).
    c.add(78, 1, 0, false, 2); c.add(78, 2, critical, true, 2); c.add(79, 1, 0, false, 2.01);
    check(c.size() == 3 && c.pendingFor(2) && !c.pendingFor(3), "targets and shots are separate");
    out.clear(); c.flush(2.035, .03, [&](const Entry& e) { out.push_back(e); });
    check(out.size() == 2 && c.size() == 1 && out[1].combatHint, "due entries flush, newer stay");
    // pellets of an already shown shot (later than the merge delay).
    {
        Collector<> late; std::vector<Entry> got;
        auto take = [&](const Entry& e) { got.push_back(e); };
        late.add(90, 7, 0, false, 10.0); late.flush(10.031, .03, take);
        late.add(90, 7, 0, false, 10.05); late.flush(10.081, .03, take);                         // nothing new
        check(got.size() == 1 && late.size() == 0, "late pellet without a new flag is merged away");
        late.add(90, 7, head, false, 10.10); late.flush(10.131, .03, take);                      // adds the head flag
        check(got.size() == 2 && got[1].flags == head && got[1].shownFlags == 0, "late head pellet becomes an update entry");
        late.add(90, 7, head, false, 10.20); late.flush(10.231, .03, take);
        check(got.size() == 2, "after the update the same flags merge away");
        late.add(90, 8, 0, false, 10.25); late.flush(10.281, .03, take);
        check(got.size() == 3, "another target of the same shell is its own marker");
        late.add(90, 7, critical, false, 10.70); late.flush(10.731, .03, take);                  // after lateWindow of the last show
        check(got.size() == 4 && got[3].shownFlags == 0, "after the late window a row is new again (bounded memory)");
        check(!got[0].update && got[1].update, "the first marker is new, the late head marker is an update");
        // the real display gate of update() (showUpdate), with shown flags 0 included.
        Settings on, off; off.headshot = false;
        auto run = [](unsigned first, unsigned later, const Settings& s) {
            Collector<> c; int shown = 0; auto gate = [&](const Entry& e) { if (showUpdate(e, s)) ++shown; };
            c.add(1, 2, first, false, 0.0); c.flush(.031, .03, gate);
            c.add(1, 2, later, false, .05); c.flush(.081, .03, gate);
            return shown;
        };
        check(run(0, head, on) == 2, "hit -> late head, headshot marker ON: the head marker updates");
        check(run(0, head, off) == 1, "hit -> late head, headshot marker OFF: no second marker (flags 0 already shown)");
        check(run(critical, head, on) == 2, "crit -> late head: crit+head marker updates");
        check(run(critical, head, off) == 1, "crit -> late head, headshot OFF: crit stays, no second marker");
        check(run(0, 0, on) == 1 && run(head, head, on) == 1, "late pellet with the same flags: merged, one marker");
        check(run(0, critical, off) == 2, "hit -> late critical: the critical colour shows even with headshot OFF");
        Collector<4> ring; std::vector<Entry> r;
        for (std::uint64_t i = 0; i < 10; ++i) { ring.add(i, 1, 0, false, 20 + i * .01); ring.flush(20 + i * .01 + .031, .03, [&](const Entry& e) { r.push_back(e); }); }
        check(r.size() == 10, "shown table is bounded and replaces its oldest rows");
    }
    Collector<4> small; for (std::uint64_t i = 0; i < 6; ++i) small.add(i, 1, 0, false, i);
    check(small.size() == 4, "bounded");
    // Kill window.
    RecentEnemies<> r; r.mark(5, 10);
    check(r.recent(5, 19.9, 10) && !r.recent(5, 20.5, 10) && !r.recent(6, 11, 10), "ten second kill window");
    for (std::uint32_t i = 100; i < 140; ++i) r.mark(i, 30 + i * .01);
    check(r.recent(139, 31.5, 10) && !r.recent(5, 31.5, 10), "oldest rows are replaced");
    // INI.
    Settings ini; bool section = false;
    std::istringstream text("[HUD]\nbEnabled=0\n[HitMarker]\nbEnabled = 1 ; on\nbKill=0\nbHeadshot=0\nbScope=0\nfScale=1.75\n[Other]\nfScale=2.5\n");
    for (std::string line; std::getline(text, line);) readLine(line, section, ini);
    check(ini.enabled && !ini.kill && !ini.headshot && !ini.scope && ini.scale == 1.75f, "MCM section read");
    Settings bad; section = false;
    std::istringstream wrong("[HitMarker]\nfScale=9\nbKill=abc\n");
    for (std::string line; std::getline(wrong, line);) readLine(line, section, bad);
    check(bad.scale == 1.f && bad.kill, "invalid values ignored");
    // kill skull size and both opacities (percent), each range-checked on its own.
    Settings look; section = false;
    std::istringstream looks("[HitMarker]\nfScale=1.5\nfKillScale=2.25\nfOpacity=40\nfKillOpacity=75\n");
    for (std::string line; std::getline(looks, line);) readLine(line, section, look);
    check(look.scale == 1.5f && look.killScale == 2.25f && look.opacity == .4f && look.killOpacity == .75f, "size/opacity read");
    Settings def;
    check(def.killScale == 1.f && def.opacity == 1.f && def.killOpacity == 1.f, "size/opacity defaults");
    Settings clamp; section = false;
    std::istringstream range("[HitMarker]\nfKillScale=0.2\nfOpacity=5\nfKillOpacity=101\n");
    for (std::string line; std::getline(range, line);) readLine(line, section, clamp);
    check(clamp.killScale == 1.f && clamp.opacity == 1.f && clamp.killOpacity == 1.f, "size/opacity out of range ignored");
    // N2: marker style 0-11
    Settings styled; section = false;
    std::istringstream styles("[HitMarker]\niStyle=11\n");
    for (std::string line; std::getline(styles, line);) readLine(line, section, styled);
    check(styled.style == 11 && def.style == 0, "style read");
    Settings badStyle; section = false;
    std::istringstream badStyles("[HitMarker]\niStyle=12\niStyle=-1\niStyle=2.5\n");
    for (std::string line; std::getline(badStyles, line);) readLine(line, section, badStyle);
    check(badStyle.style == 0, "style out of range ignored");
    check(std::string(name(Kind::criticalHead)) == "crithead" && std::string(name(Kind::kill)) == "kill", "view names");
    // kill credit follows the latest hit event on the target
    {
        LastHitters<4> h;
        check(h.lastByPlayer(7) == -1 && killCredited(true, -1), "no hit seen keeps the old rule");
        h.note(7, true); h.note(7, false);
        check(h.lastByPlayer(7) == 0 && !killCredited(true, h.lastByPlayer(7)), "follower hit after the player: no skull");
        h.note(7, true);
        check(h.lastByPlayer(7) == 1 && killCredited(true, 1) && !killCredited(false, 1), "player hit last: skull only with a recent player hit");
        for (std::uint32_t id = 10; id < 14; ++id) h.note(id, false);
        check(h.lastByPlayer(7) == -1 && h.lastByPlayer(13) == 0, "oldest row reused");
        h.note(0, false); check(h.lastByPlayer(0) == -1, "null handle ignored");
        h.clear(); check(h.lastByPlayer(13) == -1, "clear");
    }
    std::printf("%d hit marker checks passed\n", checks);
}
