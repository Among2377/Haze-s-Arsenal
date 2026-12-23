#include "../src/AdsLootPolicy.h"
#include "../src/AdsPolicy.h"
#include <cassert>
#include <set>
#include <string>
using namespace hazeADS;
int main(){
    LootBlockLease lease;
    std::set<std::string> owners{"OtherMod"};
    unsigned disabled=0,enabled=0;
    auto off=[&]{++disabled;owners.insert("HazeArsenalADS");};
    auto on=[&]{++enabled;owners.erase("HazeArsenalADS");};
    for(bool wants:{false,true,false})lease.sync(false,wants,off,on);
    assert(!lease.owned&&disabled==0&&enabled==0); // optional plugin absent
    State aim;CycleReturn cycle;
    aim.edge(true,Mode::hold,true,0xCC001011);
    auto sync=[&]{lease.sync(true,aim.active||cycle.weapon!=0,off,on);};
    for(int i=0;i<600;++i)sync();
    assert(disabled==1&&enabled==0&&owners.size()==2); // no frame-by-frame API spam
    cycle.weapon=aim.weapon;aim.cancel();
    for(int i=0;i<120;++i)sync();
    assert(disabled==1&&enabled==0); // bolt/pump return keeps popup suppressed
    assert(cycle.advance(Mode::hold,true,true,0xCC001011,false));
    aim.active=true;sync();assert(disabled==1&&enabled==0);
    aim.reset();cycle.clear();sync();
    assert(enabled==1&&owners==std::set<std::string>{"OtherMod"});
    // Stale queued cleanup reads the current desired state, not a captured exit.
    aim.edge(true,Mode::hold,true,0xCC001011);sync();
    aim.cancel();aim.active=true;sync();
    assert(enabled==1&&lease.owned);
    // Saving/loading or manual cancellation during a suspended cycle releases.
    cycle.weapon=aim.weapon;aim.cancel();sync();cycle.clear();sync();
    assert(!lease.owned&&enabled==2&&owners.contains("OtherMod"));
    owners.clear(); // simulate the other mod releasing its own token
    aim.active=true;sync();aim.reset();sync();assert(owners.empty());
    // A synchronous menu callback cannot recursively acquire the same token.
    int reentries=0;
    lease.sync(true,true,[&]{++reentries;lease.sync(true,true,[&]{++reentries;},on);},on);
    assert(reentries==1);
}
