// the sight-line calibration policy (SightCalibration.h).
#include "../src/SightCalibration.h"
#include <cassert>
#include <iostream>
#include <sstream>
using namespace hazeSightCal;
int main() {
    const Line pack{0.f, -10.f, 5.f, 0.f, 20.f, 5.f};
    // parallel move keeps the direction, tilt moves the front only
    auto t = moved(pack, Move::translate, 0.01f, -0.02f);
    assert(t[0] == 0.01f && t[3] == 0.01f && std::fabs(t[2] - 4.98f) < 1e-5f && std::fabs(t[5] - 4.98f) < 1e-5f && t[1] == -10.f);
    auto k = moved(pack, Move::tilt, 0.f, 0.05f);
    assert(k[2] == 5.f && std::fabs(k[5] - 5.05f) < 1e-5f);
    assert(valid(pack) && !valid(Line{0, 0, 0, 0, 0.5f, 0}) && !valid(Line{0, 0, 0, 0, 1, 1}));   // too short / > 10 deg
    auto near = [](float x, float y) { return std::fabs(x - y) < 1e-6f; };
    assert(near(scaledStep(0.01f, true), 0.1f) && near(scaledStep(0.1f, true), 0.1f) && near(scaledStep(0.01f, false), 0.001f) && near(scaledStep(0.001f, false), 0.001f));
    // format / parse round trip, 3 decimals, look "-" = the gun's own line
    Entry e{"HazePack_Example.esp", 0x8C0, "sights/Reflex", pack, t};
    const auto line = format(e);
    assert(line == "SIGHTCAL|HazePack_Example.esp|0x8C0|sights/Reflex|0.000,-10.000,5.000|0.000,20.000,5.000|0.010,-10.000,4.980|0.010,20.000,4.980");
    auto p = parse(line); assert(p && p->local == 0x8C0 && p->look == "sights/Reflex" && same(p->line, t) && same(p->base, pack));
    auto own = parse("SIGHTCAL|Haze_Arsenal.esp|0x1003|-|0,0,0|0,100,0|0,0,0.5|0,100,0.5"); assert(own && own->look.empty());
    assert(!parse("SIGHTCAL|a.esp|0x1|-|0,0,0|0,100,0|0,0,0") && !parse("SIGHTCAL|a.esp|zz|-|0,0,0|0,100,0|0,0,0|0,100,0") &&
           !parse("SIGHTCAL|a.esp|0x1|-|0,0,0|0,100,0|0,0,0|0,0.5,0") && !parse("OTHER|a.esp|0x1|-|0,0,0|0,100,0|0,0,0|0,100,0"));
    // store: applies only while the stored base equals the pack line; keys ignore case
    Store s; std::istringstream in(line + "\n# comment\nbroken line\n"); s.read(in);
    assert(s.entries.size() == 1 && s.rejected == 1);
    assert(same(s.apply("HAZEPACK_EXAMPLE.ESP", 0x8C0, "Sights/Reflex", pack), t));
    const Line baked = t; assert(same(s.apply("HazePack_Example.esp", 0x8C0, "sights/Reflex", baked), baked));   // pack changed: stops applying
    assert(same(s.apply("HazePack_Example.esp", 0x8C1, "sights/Reflex", pack), pack));
    const unsigned r = s.revision;
    auto m = s.move("HazePack_Example.esp", 0x8C0, "sights/Reflex", pack, Move::translate, 0.f, 0.01f);
    assert(m && std::fabs((*m)[2] - 4.99f) < 1e-4f && s.revision == r + 1);                         // continues from the stored line
    assert(!s.move("x.esp", 1, "", Line{0, 0, 0, 0, 1, 0}, Move::tilt, 0.f, 0.5f) && s.entries.size() == 1);   // would leave 10 deg
    std::ostringstream out; s.write(out); assert(out.str().find("SIGHTCAL|HazePack_Example.esp|0x8C0|sights/Reflex|") != std::string::npos);
    assert(s.reset("hazepack_example.esp", 0x8C0, "sights/reflex") && s.entries.empty() && !s.reset("a", 1, ""));
    // the "-" entry is a delta for every sight without its own entry; a sight entry wins for its sight
    {
        Store z; const Line gunLine{0.f, -10.f, 5.f, 0.f, 20.f, 5.f}, reflex{0.f, -5.f, 7.f, 0.f, 15.f, 7.f};
        auto b = z.move("p.esp", 0x800, "", gunLine, gunLine, Move::translate, 0.1f, -0.2f);
        assert(b && std::fabs((*b)[0] - 0.1f) < 1e-4f && std::fabs((*b)[2] - 4.8f) < 1e-4f);
        auto r = z.apply("p.esp", 0x800, "sights/Reflex", reflex, gunLine);
        assert(std::fabs(r[0] - 0.1f) < 1e-4f && std::fabs(r[2] - 6.8f) < 1e-4f && std::fabs(r[5] - 6.8f) < 1e-4f && r[1] == -5.f);
        assert(same(z.apply("p.esp", 0x800, "sights/Reflex", reflex, Line{0, 0, 0, 0, 100, 0}), reflex));   // gun line changed (baked)
        auto own = z.move("p.esp", 0x800, "sights/Reflex", reflex, gunLine, Move::tilt, 0.f, 0.05f);        // fine-tune from the derived line
        assert(own && std::fabs((*own)[2] - 6.8f) < 1e-4f && std::fabs((*own)[5] - 6.85f) < 1e-4f && z.entries.size() == 2);
        assert(same(z.apply("p.esp", 0x800, "sights/Reflex", reflex, gunLine), *own));                    // own entry wins
        assert(z.reset("p.esp", 0x800, "sights/Reflex") && same(z.apply("p.esp", 0x800, "sights/Reflex", reflex, gunLine), r));   // back to the delta
        const Line barrelSight = barrel;                                                                     // a sight without its own line
        auto bs = z.apply("p.esp", 0x800, "sights/Iron", barrelSight, gunLine);
        assert(std::fabs(bs[0] - 0.1f) < 1e-4f && std::fabs(bs[2] + 0.2f) < 1e-4f);
        assert(same(z.apply("p.esp", 0x801, "sights/Reflex", reflex, gunLine), reflex));                     // another gun: untouched
    }
    // EYECAL - the eye-to-sight distance per gun x sight
    {
        Store e; assert(!e.eye("p.esp", 0x800, "sights/Reflex"));
        const unsigned r0 = e.revision;
        assert(e.setEye("p.esp", 0x800, "sights/Reflex", 12.5f) == 12.5f && e.revision == r0 + 1 && *e.eye("P.ESP", 0x800, "sights/reflex") == 12.5f);
        assert(e.setEye("p.esp", 0x800, "", 1.f) == minEye && e.setEye("p.esp", 0x801, "", 99.f) == maxEye);   // clamped
        assert(!e.eye("p.esp", 0x800, "sights/Iron"));                                                        // per sight
        std::ostringstream out; e.write(out);
        assert(out.str().find("EYECAL|p.esp|0x800|sights/Reflex|12.500") != std::string::npos && out.str().find("EYECAL|p.esp|0x800|-|3.000") != std::string::npos);
        Store back; std::istringstream in(out.str() + "EYECAL|p.esp|0x802|-|2\nEYECAL|p.esp|0x802|-|abc\nEYECAL|p.esp|0x802\n"); back.read(in);
        assert(back.eyes.size() == 3 && back.rejected == 3 && *back.eye("p.esp", 0x800, "sights/Reflex") == 12.5f);
        assert(parseEye("EYECAL|q.esp|0x9|-|7.25") && parseEye("EYECAL|q.esp|0x9|-|7.25")->look.empty() && !parseEye("SIGHTCAL|q.esp|0x9|-|7"));
        assert(back.resetEye("p.esp", 0x800, "sights/Reflex") && !back.eye("p.esp", 0x800, "sights/Reflex") && !back.resetEye("p.esp", 0x800, "sights/Reflex"));
    }
    std::cout << "PASS sight_calibration\n";
    return 0;
}
