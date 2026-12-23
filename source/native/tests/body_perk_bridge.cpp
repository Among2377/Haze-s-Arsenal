#include "../src/CastInterruptPolicy.h"
#include "../src/BodyEffectRuntimePolicy.h"
#include "../src/HitConditions.h"
#include "../../marksmanship/src/ShotgunPerkPolicy.h"
#include <cassert>
#include <iostream>

namespace {
unsigned checks=0;
void check(bool value){++checks;assert(value);}
hazeCastInterrupt::Receipt left(unsigned state=5,std::uint32_t spell=10,bool ordinary=true){
 hazeCastInterrupt::Receipt r;r.hands[0]={spell,state,ordinary};return r;
}
}
int main(){
 using namespace hazeCastInterrupt;
 // Exact enum values: .any(5,6) used to incorrectly admit ready/interrupted states.
 for(unsigned state=0;state<=12;++state)check(activeState(state)==(state==5||state==6));
 check(!Receipt{}.valid());check(left().valid());check(left(6).valid());
 check(!left(3).valid());check(!left(8).valid());check(!left(5,0).valid());check(!left(5,10,false).valid());
 auto a=left();auto b=a;
 check(matches(a,b));b.hands[0].state=6;check(matches(a,b));
 check(!matches(b,a)); // casting -> charging is a new attempt, not forward progress
 b=a;b.hands[0].spell=11;check(!matches(a,b));
 b=a;b.hands[0].state=3;check(!matches(a,b));
 b=a;b.hands[0].ordinary=false;check(!matches(a,b));
 b=a;b.hands[1]={12,5,true};check(!matches(a,b)); // new active hand
 b=a;b.hands[1]={12,3,true};check(!matches(a,b)); // new prepared hand, not yet casting
 b=a;b.hands[1]={12,5,false};check(!matches(a,b)); // staff/scroll
 auto dual=a;dual.hands[1]={20,5,true};check(dual.valid());check(matches(dual,dual));
 b=dual;b.hands[1].state=6;check(matches(dual,b));
 b=dual;b.hands[0].state=6;b.hands[1].state=6;check(matches(dual,b));
 b=dual;b.hands[1]={};check(!matches(dual,b));
 b=dual;b.hands[1].spell=21;check(!matches(dual,b));
 b=dual;b.hands[1].ordinary=false;check(!b.valid());check(!matches(dual,b));
 auto prepared=a;prepared.hands[1]={25,3,true};check(prepared.valid());check(matches(prepared,prepared));
 b=prepared;b.hands[1].spell=26;check(!matches(prepared,b));
 b=prepared;b.hands[1].state=4;check(!matches(prepared,b));

 PerkIntent intent{a,100,7,3,4,186};check(intent.valid());
 check(sameOwner(intent,true,1,3,4,100,7));
 check(!sameOwner(intent,false,1,3,4,100,7)); // registration/effects off
 check(!sameOwner(intent,true,0,3,4,100,7)); // perk removed
 check(!sameOwner(intent,true,1,4,4,100,7)); // load/new-game session
 check(!sameOwner(intent,true,1,3,5,100,7)); // equip/combat epoch
 check(!sameOwner(intent,true,1,3,4,101,7)); // different weapon
 check(!sameOwner(intent,true,1,3,4,0,7)); // unequipped
 check(!sameOwner(intent,true,1,3,4,100,8)); // same WEAP, different modified instance
 auto bad=intent;bad.perk=185;check(!bad.valid());bad=intent;bad.weapon=0;check(!bad.valid());
 bad=intent;bad.cast={};check(!bad.valid());

 // Test the actual provider's pure request constructor and actual C04 admission.
 using namespace hazeEffects;
 Requests<> requests;check(witchHunterRequest(intent,5,100,requests));check(requests.size==1);
 const auto spec=requests.items[0];check(spec.enabled&&spec.valid()&&spec.kind==Kind::castInterrupt);
 check(spec.parts==0&&spec.need==0&&spec.immune==0&&spec.classes==(1u<<5));
 check(spec.chance==1&&spec.cooldown==0&&spec.magnitude==0&&spec.duration==0);
 check(spec.castIntent.weapon==100&&spec.castIntent.owner==7&&spec.castIntent.cast.hands[0].spell==10);
 Requests<> rejected;check(!witchHunterRequest(intent,4,100,rejected));check(!witchHunterRequest(intent,5,101,rejected));
 check(!witchHunterRequest(bad,5,100,rejected));check(rejected.size==0);
 for(unsigned i=1;i<8;++i)check(witchHunterRequest(intent,5,100,requests));
 check(!witchHunterRequest(intent,5,100,requests)&&requests.size==8);
 hazeHit::ShotTargetOnce<256> once;Cooldowns<256> cooldowns;Conditions c;c.cls=5;
 // No confirmed CIF region is necessary for this existing all-body perk.
 check(!c.partKnown&&filter(spec,c)==Reason::fire);
 unsigned rolls=0;auto roll=[&]{++rolls;return .5f;};
 check(admit(spec,c,1,20,1,once,cooldowns,roll)==Reason::fire);
 for(unsigned pellet=1;pellet<8;++pellet)check(admit(spec,c,1,20,1,once,cooldowns,roll)==Reason::duplicate);
 check(rolls==1);check(admit(spec,c,1,21,1,once,cooldowns,roll)==Reason::fire);check(rolls==2);
 // C04 does not add a second ten-second timer: a new authorized shell is admitted.
 check(admit(spec,c,2,20,2,once,cooldowns,roll)==Reason::fire);
 for(const auto& row:cooldowns.rows)check(row.until==0);
 // Existing per-target timer remains authoritative and serializable (HSGP unchanged).
 double witchDue=0;check(haze::marksmanship::shotgun::claim(witchDue,5,10));check(witchDue==15);
 check(!haze::marksmanship::shotgun::claim(witchDue,14.99,10));check(haze::marksmanship::shotgun::claim(witchDue,15,10));

 // Real hit snapshot: receipt belongs to one open terminal call. A nested or
 // closed call cannot leak it; matching synchronous CIF callbacks share it.
 RE::TESObjectWEAP weapon;weapon.id=100;RE::Actor victim{20};RE::HitData hit;
 hit.weapon=&weapon;hit.target.value=20;hit.sourceRef.value=8;hit.aggressor.value=9;
 check(!hazeHit::recordCastIntent(hit,intent));
 {
  hazeHit::Scope scope(hit,&victim,true,8);check(hazeHit::recordCastIntent(hit,intent));
  check(hazeHit::current(hit)->castIntent.cast.hands[0].spell==10);
  {hazeHit::Scope cif(hit,&victim,false,8);check(hazeHit::current(hit)->castIntent.valid());}
  RE::HitData inner=hit;inner.sourceRef.value=18;
  {hazeHit::Scope nested(inner,&victim,true,18);check(!hazeHit::current(inner)->castIntent.valid());check(!hazeHit::current(hit));}
  check(hazeHit::current(hit)->castIntent.valid());
  auto wrong=intent;wrong.weapon=101;check(!hazeHit::recordCastIntent(hit,wrong));
 }
 check(!hazeHit::current(hit));
 {hazeHit::Scope reused(hit,&victim,true,8);check(!hazeHit::current(hit)->castIntent.valid());}
 {
  hazeHit::Scope old(hit,&victim,true,8);check(hazeHit::recordCastIntent(hit,intent));
  hazeHit::newSession();check(!hazeHit::current(hit));check(!hazeHit::recordCastIntent(hit,intent));
 }
 WorkGate gate;gate.resume();const auto token=gate.token();auto task=gate.hold(token,1);check(bool(task));
 auto copy=intent;intent.cast.hands[0].spell=99;check(copy.cast.hands[0].spell==10); // value-only queued identity
 gate.suspend();check(!gate.valid(token)&&gate.count()==1);task.reset();check(gate.count()==0);
 std::cout<<"body_perk_bridge: "<<checks<<" checks passed; real provider/admission/scope/owner/caster contracts\n";
}
