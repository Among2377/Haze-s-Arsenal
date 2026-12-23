#include "../../marksmanship/src/ProjectileCleanupPolicy.h"
#include <cassert>
#include <cstdio>
#include <limits>
#include <unordered_map>

struct Shot { bool shellHits=false, live=true; };
using Table=std::unordered_map<unsigned,Shot>;
using haze::marksmanship::ProjectileCleanup;
int main() {
    ProjectileCleanup cleanup;
    Table shots;
    for(unsigned i=0;i<513;++i) shots[i]={false,true};
    std::size_t visits=0;
    auto invalid=[&](const Shot& shot){++visits;return !shot.live;};
    // Four seconds at 64 updates/s: 16 bounded maintenance scans, not 256.
    for(unsigned tick=0;tick<256;++tick) cleanup.run(shots,tick/64.0,false,invalid);
    assert(shots.size()==513 && visits==16*513);
    const auto generalVisits=visits;
    shots[0].live=false;
    assert(cleanup.run(shots,3.984375,false,invalid)==0); // still inside prior interval
    assert(cleanup.run(shots,4.0,false,invalid)==1);
    assert(!shots.contains(0) && shots.size()==512);
    visits=0;
    assert(cleanup.run(shots,100,false,invalid)==0 && visits==0); // no scan at threshold
    // Pending Counter Blast only checks shells when full maintenance isn't due.
    shots[1]={true,false};shots[2]={true,true};shots[3]={false,false};
    assert(cleanup.run(shots,100,true,invalid)==1);
    assert(!shots.contains(1) && shots.contains(2) && shots.contains(3) && visits==2);
    shots[2].live=false;
    assert(cleanup.run(shots,100.001,true,invalid)==1); // next update, no .25s delay
    assert(!shots.contains(2) && shots.contains(3));
    // A full pass with Counter Blast does not resolve each shell twice.
    for(unsigned i=600;i<610;++i)shots[i]={true,true};
    visits=0;const auto size=shots.size();
    assert(cleanup.run(shots,101,true,invalid)==1 && visits==size);
    assert(!shots.contains(3));
    // Session reset makes the initial scan immediate in the reset clock domain.
    cleanup.reset();visits=0;
    cleanup.run(shots,0,false,invalid);
    assert(visits==shots.size());
    visits=0;
    cleanup.run(shots,std::numeric_limits<double>::quiet_NaN(),false,invalid);
    assert(visits==0);
    // Large time gaps perform exactly one pass (no backlog of scan tasks).
    cleanup.run(shots,100000,false,invalid);
    assert(visits==shots.size());
    std::printf("projectile_cleanup: pass; live rows=513, updates=256, before handle probes=%u, after=%zu (policy only, no game FPS claim)\n",513*256,generalVisits);
}
