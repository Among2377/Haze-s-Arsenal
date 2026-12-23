// HazeCoreView.txt parser and sight choice.
#include "CoreViewPolicy.h"
#include "SlidePolicy.h"
#include <cassert>
#include <iostream>
#include "AimStill.h"
#include "AkimboFirePolicy.h"
int main() {
    using namespace hazeCoreView;
    const auto t = parse("# c\r\nHazeCoreView|1\r\nSIGHTLINE|0x101F|-|1,-14,6|1,20,6\r\nSIGHTLINE|0x101F|part_030|1,-14,8|1,-3,8|18\r\nSHOTLAYER|0x101F\r\nHIPREADY|0x1022\n"
        "SIGHTLINE|0x101F|-|0,0,0|0,9,0\nSIGHTLINE|0x1022|-|0,0,0|0,.5,0\nSIGHTLINE|0x1022|-|0,0,0|5,5,0\nSIGHTLINE|0x1022|-|0,0|0,9,0\nSIGHTLINE|0x1022|part_1|0,0,0|0,9,0|50\nFOO|0x1022\nSHOTLAYER|1022\n");
    assert(t.header && t.guns.size() == 2 && t.rejected == 7);
    const auto* g = t.find(0x101F); assert(g && g->shotLayer && !g->hipReady && g->sights.size() == 2 && t.find(0x1022)->hipReady && !t.find(0x1000));
    const std::vector<std::string> none, dot{"part_010", "part_030"}, other{"part_031"};
    assert(choose(*g, none)->part.empty() && choose(*g, other)->part.empty() && choose(*g, dot)->part == "part_030" && choose(*g, dot)->eye == 18.f && choose(*g, dot)->line[4] == -3.f);
    const auto fd = parse("HazeCoreView|1\nSIGHTLINE|0x101F|-|1,-14,6|1,20,6\nSIGHTLINE|0x101F|part_030|1,-14,8|1,-3,8|18\nSIGHTFOLD|0x101F|A,B|C|1,-14,5|1,20,5|12\n"
        "SIGHTFOLD|0x101F|A|C|1,-14,5|1,20,5|12\nSIGHTFOLD|0x1022|A,|C|1,-14,5|1,20,5|12\nSIGHTFOLD|0x1022|A|C|1,-14,5|1,20,5\n");
    const auto* fg = fd.find(0x101F); assert(fd.rejected == 3 && fg && fg->fold && fg->fold->up.size() == 2 && fg->fold->down[0] == "C");
    assert(choose(*fg, none, true)->part == "folded" && choose(*fg, none, true)->line[2] == 5.f && choose(*fg, none)->part.empty() && choose(*fg, dot, true)->part == "part_030" && optic(*fg, dot) && !optic(*fg, none));
    assert(!choose(*t.find(0x1022), none)); assert(!parse("x").header && parse("").guns.empty() && parse("\xEF\xBB\xBFHazeCoreView|1").header);
    const auto sl = parse("HazeCoreView|1\nSLIDE|0x1031|R|1911.002|1,2,3|0,-3,0\nSLIDE|0x1031|L|1911|1,2,3|0,-3,0\nSLIDE|0x1031|L|1911|1,2,3|0,-3,0\nSLIDE|0x1007|R|HazeSlide|0,0,0|0,0,0\nSLIDE|0x1007|X|HazeSlide|0,0,0|0,-3,0\nSLIDE|0x1007|R||0,0,0|0,-3,0\nSLIDE|0x1007|R|HazeSlide|0,0|0,-3,0\n");
    assert(sl.slides.size() == 2 && sl.rejected == 5 && sl.guns.empty() && sl.slide(0x1031, 0)->node == "1911.002" && sl.slide(0x1031, 1)->travel[1] == -3.f && !sl.slide(0x1007, 0));
    {
        using namespace hazeSlide; Hand h; h.observe(false, 10, true); assert(h.travel(10) == 0);
        h.shot(11); assert(h.travel(11) == 0 && h.travel(11.03) == 1.f && h.travel(11.2) == 0);           // rounds left: a full cycle
        h.shot(12); h.observe(true, 12, false); assert(h.travel(12.012) > .4f && h.travel(12.03) == 1.f && h.travel(20) == 1.f);   // the last round: stays open
        h.observe(false, 21, false); assert(h.travel(21) == 1.f && h.travel(21.03) < 1.f && h.travel(21.03) > 0 && h.travel(21.06) == 0);   // reloaded: runs forward
        h.observe(true, 30, true); assert(h.travel(30) == 1.f); h.observe(false, 31, true); assert(h.travel(31) == 0);   // drawn empty / drawn loaded
        h.shot(40); h.shot(40.05); assert(h.travel(40.08) == 1.f);
        assert(heldOpen(0, false, false, false, false) && !heldOpen(1, false, false, false, false) && heldOpen(1, true, false, false, false));
        assert(heldOpen(0, false, true, true, false) && !heldOpen(0, false, true, true, true) && !heldOpen(0, false, true, false, false));
    }
    {   // V6: the eye offset is learnt only at a real standstill
        hazeAimStill::Gate g; const float dt = 1.f / 60.f; float x = 0; bool any = false;
        assert(!g.still({0, 0, 0}, {0, 0, 0}, dt)); for (int i = 0; i < 6; ++i) any |= g.still({0, 0, 0}, {0, 0, 0}, dt); assert(!any); for (int i = 0; i < 4; ++i) any |= g.still({0, 0, 0}, {0, 0, 0}, dt); assert(any);
        any = false; for (int i = 0; i < 120; ++i) { x += 80.f * dt; any |= g.still({x, 0, 0}, {x, 0, 0}, dt); } assert(!any);                    // walking
        for (float v = 80.f; v > 14.f; v *= .9f) { x += v * dt; any |= g.still({x, 0, 0}, {x - .5f, 0, 0}, dt); } assert(!any);                  // slowing down
        any = false; for (int i = 0; i < 30; ++i) any |= g.still({x, 0, 0}, {x + (i % 2 ? .6f : 0.f), 0, 0}, dt); assert(!any);                  // the node still moves
        for (int i = 0; i < 12; ++i) any |= g.still({x + .05f * (i % 2), 0, 0}, {x, 0, 0}, dt); assert(any);                                   // idle sway
    }
    {   // V6: canted akimbo fire
        using namespace hazeAkimbo; Playback p; assert(visualAction(1, false, true) == 1 && visualAction(3, false, false) == 5 && visualAction(0, false, true) == 0);
        assert(visualAction(1, true, false) == 11 && visualAction(2, true, false) == 12 && visualAction(3, true, false) == 15 && visualAction(0, true, true) == 10 && visualAction(0, true, false) == 0);
        p.shot(1); assert(p.mask() == 1 && p.holding()); p.advance(.3); assert(p.mask() == 0 && p.holding()); p.advance(.8); assert(!p.holding()); p.shot(2); p.clear(); assert(!p.holding() && p.mask() == 0); p.shot(0); assert(!p.holding());
    }
    {   // V6: SCOPE line
        const auto t = hazeCoreView::parse("HazeCoreView|1\nSCOPE|0x100F\nHIPREADY|0x1010\nSCOPE|0x100F|x\n"); assert(t.find(0x100F)->scope && !t.find(0x1010)->scope && t.rejected == 1);
    }
    std::cout << "core view ok\n";
}
