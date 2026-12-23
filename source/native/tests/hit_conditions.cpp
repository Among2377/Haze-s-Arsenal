// read-only condition foundations (pure policy).
#include "../src/HitConditionPolicy.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <string_view>
#include <vector>
using namespace hazeHit;
static std::array<std::uint8_t,32> slots(std::initializer_list<std::pair<int,std::uint8_t>> worn){
 std::array<std::uint8_t,32> s{};for(auto [slot,bits]:worn)s[slot-30]|=bits;return s;
}
void wearTests(){
 const auto body=slotMask(std::vector<int>{32}),arm=slotMask(std::vector<int>{33,34});
 assert(slotMask(std::vector<int>{30,32,-1,0,62,61,29})==((1u<<0)|(1u<<2)|(1u<<31)));
 // Unknown: no inventory data, or CIF gave no anatomical slot (Default/Extra).
 auto w=wear(false,body,slots({{32,wornHeavy}}));assert(w.coverage==Coverage::unknown&&w.armor==ArmorClass::unknown&&w.isArmor==Tri::unknown);
 w=wear(true,0,slots({{32,wornHeavy}}));assert(w.coverage==Coverage::unknown&&w.isArmor==Tri::unknown);
 // Bare: data known, nothing worn on the linked slots.
 w=wear(true,body,slots({{33,wornHeavy}}));assert(w.coverage==Coverage::none&&w.armor==ArmorClass::none&&w.isArmor==Tri::no);
 // Clothing counts as present but is not armor.
 w=wear(true,body,slots({{32,wornCloth}}));assert(w.coverage==Coverage::present&&w.armor==ArmorClass::cloth&&w.isArmor==Tri::no);
 w=wear(true,body,slots({{32,wornLight}}));assert(w.armor==ArmorClass::light&&w.isArmor==Tri::yes);
 w=wear(true,body,slots({{32,wornHeavy}}));assert(w.armor==ArmorClass::heavy&&w.isArmor==Tri::yes);
 // Several kinds on the linked slots: mixed, never collapsed into "heavy".
 w=wear(true,arm,slots({{33,wornCloth},{34,wornHeavy}}));assert(w.coverage==Coverage::present&&w.armor==ArmorClass::mixed&&w.isArmor==Tri::unknown);
 w=wear(true,body,slots({{32,wornCloth|wornLight}}));assert(w.armor==ArmorClass::mixed);
 // Partially covered linked slots: still present, class from what is worn.
 w=wear(true,arm,slots({{33,wornLight}}));assert(w.coverage==Coverage::present&&w.armor==ArmorClass::light);
}
void blockAndCritical(){
 assert(block(false,false)==Block::none&&block(true,false)==Block::shield&&block(true,true)==Block::weapon&&block(false,true)==Block::weapon);
 for(int m=0;m<16;++m){
  Critical c{bool(m&1),bool(m&2),bool(m&4),true};
  assert(c.legacyEngine()==c.flag);
  assert(c.engine()==(c.flag&&!c.ignore));            // CIF definition
  assert(c.resolved()==(c.flag||c.custom));            // Haze definition + own roll
  assert(c.resolvedCif()==((c.flag&&!c.ignore)||c.custom));
 }
 // Haze's own sniper critical never sets the engine flag: a flag-only test misses it.
 Critical own{false,false,true,true};assert(!own.engine()&&!own.legacyEngine()&&own.resolved()&&own.resolvedCif());
 Critical ignored{true,true,false,true};assert(ignored.legacyEngine()&&!ignored.engine()&&ignored.resolved()&&!ignored.resolvedCif());
}
void damageStages(){
 // Haze hook outermost: race/falloff/perks before CIF location.
 Damage a;a.record(Stage::engine,10);a.record(Stage::race,8);a.record(Stage::falloff,6);a.record(Stage::perks,7.2f);
 a.record(Stage::beforeLocation,7.2f);a.record(Stage::afterLocation,14.4f);
 assert(!a.locationFirst()&&a.get(Stage::race)==8&&a.has(Stage::afterLocation));
 // CIF outermost: location first, Haze stages afterwards.
 Damage b;b.record(Stage::beforeLocation,10);b.record(Stage::afterLocation,20);b.record(Stage::engine,20);b.record(Stage::race,16);b.record(Stage::perks,19.2f);
 assert(b.locationFirst()&&b.get(Stage::engine)==20);
 // Unreached or invalid stages stay NaN/unset.
 Damage c;c.record(Stage::race,std::nanf(""));assert(!c.has(Stage::race)&&std::isnan(c.get(Stage::race))&&!c.locationFirst());
}
void healthFormula(){
 // Identical to Runtime.h: health()=max(0,HP); maximum()=max(health(),GetActorValueMax).
 auto existing=[](float hp,float av){const float h=std::max(0.f,hp);return std::pair{h,std::max(h,av)};};
 for(float hp:{0.f,1.f,50.f,99.5f,100.f,180.f,-5.f})for(float av:{0.f,1.f,100.f,150.f}){
  const auto e=existing(hp,av);const auto n=health(hp,av);
  assert(n.current==e.first&&n.maximum==e.second);
  assert(n.lost()==e.second-e.first&&n.lost()>=0);
 }
 const auto buffed=health(180,150);assert(buffed.maximum==180&&buffed.lost()==0&&buffed.fraction()==1);
 const auto bad=health(std::nanf(""),100);assert(bad.current==0&&bad.maximum==100);
 assert(health(0,0).fraction()==0);
}
void shotTargetOnce(){
 ShotTargetOnce<4> once;
 assert(once.claim(7,0x100,1.0)&&!once.claim(7,0x100,1.5));   // same shell, same target: once
 assert(once.claim(7,0x200,1.5));                               // same shell, other target
 assert(once.claim(8,0x100,1.6));                               // next shell
 assert(!once.claim(0,0x100,1)&&!once.claim(7,0,1));            // invalid identities never claim
 assert(!once.claim(9,1,std::nanf(""))&&!once.claim(9,1,1,-1)); // invalid clock/window
 // (G-11 F4): saturation with live rows refuses; never evicts a live pair.
 assert(once.claim(9,0x300,1.7));                               // 4/4 live
 assert(!once.claim(10,0x400,1.8)&&once.refusedSaturated==1);   // new pair refused while saturated
 assert(!once.claim(7,0x100,1.9));                              // the original pair still blocked
 // Expired rows are reused first, then duplicates are blocked again.
 assert(once.claim(7,0x100,6.2));                               // all rows expired (window 5): reuse
 assert(!once.claim(7,0x100,6.3));
 // G-11 reproduction on the default size: 128 other live pairs must not let a duplicate through.
 ShotTargetOnce<> big;
 assert(big.claim(10,100,1));
 for(std::uint64_t s=11;s<=138;++s)big.claim(s,200,1.1);
 assert(!big.claim(10,100,1.2));                                // C02 accepted this duplicate
 assert(big.refusedSaturated==1);                               // shot 138 was refused (table already full)
 // Clock reset (load) without clear(): rows count as expired, never block forever.
 assert(big.claim(500,1,0.5));
 big.clear();assert(big.claim(10,100,0)&&big.refusedSaturated==0);
 assert(sizeof(big.rows)==128*sizeof(ShotTargetOnce<>::Row));
 // per effect kind; finite windows only (G-12: +inf was accepted).
 ShotTargetOnce<8> kinds;
 assert(kinds.claim(1,0x10,0,5,1)&&kinds.claim(1,0x10,0,5,2)&&!kinds.claim(1,0x10,0.1,5,1)&&!kinds.claim(1,0x10,0.1,5,2));
 assert(kinds.claim(1,0x10,0.2,5,3)&&kinds.claim(1,0x11,0.2,5,1)&&kinds.claim(2,0x10,0.2,5,1)); // other kind/target/shot
 assert(!kinds.claim(9,9,0,std::numeric_limits<double>::infinity())&&!kinds.claim(9,9,0,std::nan("")));
 assert(!kinds.claim(9,9,std::numeric_limits<double>::infinity()));
 // A shotgun shell: eight pellets on one target -> one claim per kind; all pellets still deal damage (not asked here).
 ShotTargetOnce<16> shell;int granted=0;for(int pellet=0;pellet<8;++pellet)granted+=shell.claim(77,0x20,1.0+pellet*1e-3,5,1);
 assert(granted==1);
 // Two targets hit by the same shell each get their own once.
 assert(shell.claim(77,0x21,1.01,5,1)&&!shell.claim(77,0x21,1.02,5,1));
}
int main(int argc,char** argv){
 const std::string_view mode=argc>1?argv[1]:"all";
 if(mode=="wear"||mode=="all")wearTests();
 if(mode=="flags"||mode=="all")blockAndCritical();
 if(mode=="stages"||mode=="all"){damageStages();healthFormula();}
 if(mode=="once"||mode=="all")shotTargetOnce();
 std::cout<<"hit conditions "<<mode<<" passed\n";
}
