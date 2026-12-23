#include "../src/LocationalDebugPolicy.h"
#include <cassert>
#include <sstream>
#include <iostream>
using namespace hazeLocation;
using namespace hazeLocation::debug;
void settingsArmor(){
 Settings s;assert(!s.hitMessages);
 std::istringstream def("[LocationalDamage]\nbHitMessages=0\n");readSettings(def,s);assert(!s.hitMessages);
 std::istringstream saved("[LocationalDamage]\nbHitMessages=1\nbHitMessages=2\n[Other]\nbHitMessages=0\n");readSettings(saved,s);assert(s.hitMessages);
 const std::array input{-1,0,29,30,31,61,62,99};assert(slotMask(input)==0x80000003u);
 const std::array invalid{-1,29,62};assert(slotMask(invalid)==0);
 std::array<Armor,32> gear;gear.fill(Armor::none);
 gear[0]=Armor::clothing;gear[1]=Armor::light;gear[31]=Armor::heavy;
 assert(covered(0,gear)==Armor::unknown);
 assert(covered(4,gear)==Armor::none);
 assert(covered(1,gear)==Armor::clothing);
 assert(covered(2,gear)==Armor::light);
 assert(covered(0x80000003u,gear)==Armor::heavy);
 for(auto a:{Armor::none,Armor::clothing,Armor::light,Armor::heavy})for(auto b:{Armor::none,Armor::clothing,Armor::light,Armor::heavy})assert(merge(a,b)==merge(b,a));
}
void counts(){
 Mailbox m;
 // Same shell/target, five successful pellets: head3/arm2 exactly.
 for(unsigned i=0;i<5;i++)assert(m.count(1,20,i,i<3?Region::head:Region::arms,10.+.001*i));
 assert(!m.count(1,20,0,Region::head,10.01));
 assert(!m.count(1,20,64,Region::head,10.01));
 assert(!m.takeShell(10.05));
 auto a=m.takeShell(10.15);assert(a&&a->counts[1]==3&&a->counts[3]==2);
 assert(!m.pending);assert(!m.takeShell(10.5));
 // Separate targets and separate shells never merge counts.
 assert(m.count(1,21,0,Region::legs,10.2));assert(m.count(2,20,0,Region::torso,10.2));
 assert(!m.takeShell(10.3));auto b=m.takeShell(10.5);assert(b&&b->victim==21&&b->counts[4]==1);
 auto c=m.takeShell(10.8);assert(c&&c->id==2&&c->counts[5]==1);
 // Late pellet updates the original cumulative result, duplicate remains ignored.
 assert(m.count(1,20,5,Region::arms,10.9));assert(!m.count(1,20,0,Region::head,10.9));
 auto d=m.takeShell(11.1);assert(d&&d->counts[1]==3&&d->counts[3]==3);
 // High index is safe and counted once (no signed/undefined shift).
 assert(m.count(3,20,63,Region::neck,11.2));auto e=m.takeShell(11.5);assert(e&&e->seen==(std::uint64_t{1}<<63));
 m.reset();assert(!m.pending&&!m.takeShell(12));
 // Saturated fixed storage drops diagnostics only, no growth/overwrite.
 for(unsigned i=0;i<Mailbox::capacity;i++)assert(m.count(i+1,42,0,Region::head,20));
 assert(!m.count(999,42,0,Region::head,20));assert(m.overflow==1);
 // Long UI stall: stale messages never flood the reopened game.
 assert(!m.takeShell(23));m.refreshPending();assert(!m.pending);
 assert(m.count(999,42,0,Region::head,41));
}
void throttle(){
 Mailbox m;assert(m.reserveSample(1));assert(!m.reserveSample(1.1));assert(m.reserveSample(1.5));
 m.sample({4,false,Region::head,Armor::heavy},2);
 auto a=m.takeSample(2);assert(a&&a->cls==4&&a->armor==Armor::heavy);
 m.sample({3,true,Region::torso,Armor::light},2.01);assert(!m.takeSample(2.1));assert(m.takeSample(2.25));
 m.sample({2,false,Region::arms,Armor::clothing},3);assert(!m.takeSample(6));assert(!m.pending);
 // At most one emission per0.25s across ordinary and shell reports.
 m.reset();assert(m.count(1,20,0,Region::head,10));m.sample({0,false,Region::torso,Armor::none},10);
 assert(m.takeShell(10.2));assert(!m.takeSample(10.2));assert(m.takeSample(10.45));
 // Reset on OFF/load leaves no old target or pending sample.
 m.reset();assert(!m.pending&&!m.ordinary);for(const auto& x:m.shells)assert(!x.id);
}
int main(){settingsArmor();counts();throttle();std::cout<<"location debug settings/armor/counts/throttle passed\n";}
