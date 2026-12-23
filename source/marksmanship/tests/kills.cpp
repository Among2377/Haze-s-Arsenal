#include "DirectKillPolicy.h"
#include "EndlessPolicy.h"
#include <iostream>
#include <limits>
#include <cstdlib>
using namespace haze::marksmanship;
int main(){
 int n=0;auto check=[&](bool ok,const char* name){++n;if(!ok){std::cerr<<name<<'\n';std::exit(1);}};
 check(!takeDirectKill(1,true,true).target,"no stale last-hit kill outside a synchronous damage scope");
 {
  DirectDamageScope collision(true);auto outer=directDamage;
  {
   DirectDamageScope impacts(true);
   check(directDamage==outer,"nested engine impact handlers share the collision receipt");
   *directDamage={1,42,WeaponClass::sniper,false};
  }
  check(directDamage==outer&&directDamage->target==1,"receipt survives inner ProcessImpacts until HandleHits returns");
  check(!takeDirectKill(2,true,true).target,"unrelated victim not credited");
  check(!takeDirectKill(1,false,true).target,"follower or another NPC final blow excluded");
  check(!takeDirectKill(1,true,false).target,"disabled optional patch excluded");
  check(!directDamage->consumed,"ineligible calls do not consume the confirmed receipt");
  auto r=takeDirectKill(1,true,true);
  check(r.target==1&&r.weapon==42&&r.cls==WeaponClass::sniper,"confirmed direct sniper hit can enter death callback regardless of early engine death flags");
  check(!takeDirectKill(1,true,true).target,"reentrant death callback cannot duplicate same hit");
 }
 check(directDamage==nullptr,"receipt gone after collision; no later bleed or console kill attribution");
 {
  DirectDamageScope impacts(true);*directDamage={3,44,WeaponClass::assault,false};auto outer=directDamage;
  {
   DirectDamageScope separate;check(directDamage!=outer,"explicit separate damage has isolated receipt");
   *directDamage={4,45,WeaponClass::sniper,false};
   check(takeDirectKill(4,true,true).weapon==45,"separate sniper critical damage can own final blow");
  }
  check(directDamage==outer&&takeDirectKill(3,true,true).weapon==44,"outer direct hit restored after nested damage");
 }
 // A queued HitData arrives AFTER the projectile collision scope ended.
 // The damage handler, not that completed collision, must own the receipt.
 {
  DirectDamageScope applyHit;
  *directDamage={11,55,WeaponClass::sniper,false};
  auto r=takeDirectKill(11,true,true);
  check(r.weapon==55&&r.cls==WeaponClass::sniper,"queued projectile applies direct sniper death with original weapon");
  check(!takeDirectKill(11,true,true).target,"same damage cannot grant Blood Money twice");
 }
 check(!takeDirectKill(11,true,true).target,"later damage cannot reuse completed firearm hit");
 {
  DirectDamageScope applyHit;*directDamage={11,55,WeaponClass::sniper,false};
  {
   DirectDamageScope nestedOrdinaryHit;
   check(!takeDirectKill(11,true,true).target,"nested ordinary hit cannot inherit outer gun even for same victim");
  }
  check(takeDirectKill(11,true,true).weapon==55,"outer gun attribution restored after nested ordinary hit");
 }
 for(unsigned r=1;r<=3;++r)check(endlessEligible(true,true,true,WeaponClass::assault,r),"completed player kill with equipped AR qualifies regardless of damage source");
 check(!endlessEligible(false,true,true,WeaponClass::assault,3),"start-of-death event cannot roll");
 check(!endlessEligible(true,false,true,WeaponClass::assault,3),"follower kill cannot roll");
 check(!endlessEligible(true,true,false,WeaponClass::assault,3),"missing actor cannot roll");
 check(!endlessEligible(true,true,true,WeaponClass::sniper,3),"previous AR shot while sniper equipped cannot roll");
 check(!endlessEligible(true,true,true,WeaponClass::none,3),"unequipped cannot roll");
 check(!endlessEligible(true,true,true,WeaponClass::assault,0),"no perk cannot roll");
 check(bloodMoneyGold(5,3)==10,"level5 rank3 adds10 gold without replacing existing corpse gold");
 check(bloodMoneyGold(5,1)==5&&bloodMoneyGold(5,2)==7,"rank1 payout and rank2 floors7.5 gold");
 check(bloodMoneyGold(100,1)==100&&bloodMoneyGold(100,2)==150&&bloodMoneyGold(100,3)==200,"level100 three rank payouts");
 check(bloodMoneyGold(5,0)==0&&bloodMoneyGold(5,4)==0,"invalid perk rank grants nothing");
 check(bloodMoneyGold(0,3)==0&&bloodMoneyGold(-1,3)==0,"nonpositive skill grants nothing");
 check(bloodMoneyGold(std::numeric_limits<float>::quiet_NaN(),3)==0,"invalid skill cannot turn into integer payout");
 std::cout<<"PASS: "<<n<<" direct-kill policy checks; engine death timing still needs in-game validation.\n";
}
