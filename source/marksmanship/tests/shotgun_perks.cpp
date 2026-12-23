#include "../src/ShotgunPerkPolicy.h"
#include "../src/ShotgunPelletPerks.h"
#include "../src/MovementPolicy.h"
#include "../src/CenterNotices.h"
#include "../../native/src/Magazine.h"
#include "../../native/src/BallisticPolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
using namespace haze::marksmanship;
int main(){
 using namespace shotgun;
 for(unsigned pellets=1;pellets<=64;++pellets){
  ShellHits s(pellets);
  for(unsigned i=1;i<=pellets;++i){auto row=s.hit(17);assert(row);assert(s.reached(*row)==(i*5>=pellets*4));}
  assert(!s.hit(17)&&!s.hit(18));
  ShellHits split(pellets);for(unsigned i=0;i<pellets;++i){auto row=split.hit(100+i);assert(row);if(pellets>1)assert(!split.reached(*row));}
 }
 assert(!ShellHits(0).hit(1)&&!ShellHits(65).hit(1));
 assert(threshold(8)==7&&threshold(11)==9&&threshold(13)==11&&threshold(16)==13);
 for(float feet:{15.f,20.f,30.f}){float d=feet*unitsPerFoot;assert(within(d*d,feet));assert(!within(d*d+1,feet));}
 assert(!within(-1,30)&&!within(std::numeric_limits<float>::quiet_NaN(),30));
 for(unsigned r=1;r<=3;++r){assert(shotgunPelletBonus(shotgunPelletPerks,[r](unsigned f){return f==heavyPayload?r:0u;})==r);assert(burnMagnitude(1e6f,90,r)==90);}
 assert(burnMagnitude(1000,100,1)==15&&burnMagnitude(1000,100,2)==20&&burnMagnitude(1000,100,3)==25);
 assert(burnMagnitude(1000,0,3)==0&&burnMagnitude(1000,100,4)==0);
 for(unsigned state=0;state<20;++state)assert(counterAttack(state)==(state>=1&&state<=3));
 Cooldown a,b;assert(claim(a.counter,0,20));assert(!claim(a.counter,19.999,20));assert(claim(b.counter,1,20));assert(claim(a.counter,20,20));
 assert(claim(a.witch,1,10)&&claim(a.boom,1,25)); // independent effect cooldowns
 assert(spread(0)==1&&spread(5)==.75f&&spread(6)==1);
 assert(movementRecovery(WeaponClass::shotgun,true,false,1)==.5f);
 assert(movementRecovery(WeaponClass::shotgun,false,true,2)==1);
 assert(movementRecovery(WeaponClass::shotgun,false,false,2)==0);
 // Ammo stays reserved in inventory until firing. Refill cannot conjure rounds,
 // exceed capacity or clear the separately proven pump obligation.
 for(int stock=0;stock<=10;++stock)for(int loaded=0;loaded<=std::min(stock,7);++loaded)for(int add=1;add<=3;++add){
  ufg::Magazine m;m.capacity=7;m.loaded=loaded;m.needsCycle=m.cycleBlocked=true;
  m.refillUpToCapacity(stock,add);assert(m.loaded==std::min({7,stock,loaded+add}));assert(m.needsCycle&&m.cycleBlocked);
 }
 // User JSON(3): bloom is zero, center cone never grows with repeated firing.
 ufg::GunTuning tuning{3.15f,.1f,0,1,.1f,.7f,1.5f};ufg::Bloom bloom;
 for(int i=0;i<100;++i){assert(std::abs(bloom.fire(tuning,i*.01,false,false)-.1f)<1e-6);assert(std::abs(bloom.fire(tuning,i*.01,true,true)-.105f)<1e-6);}
 assert(persistentProc(184)&&!persistentProc(181)&&!persistentProc(185)&&!persistentProc(186)&&!persistentProc(189));
 // F3: Counter Blast marker boundary is the proc shell, by shell lifetime.
 {
  CounterMarkQueue<int> q;std::vector<int> cast;auto record=[&](int t){cast.push_back(t);};
  auto shellA=std::make_shared<ShellHits>(8),shellB=std::make_shared<ShellHits>(8);
  assert(q.add(101,0x101,shellA)&&q.pending(0x101));
  assert(!q.add(101,0x101,shellA)&&!q.add(101,0x101,shellB)); // pending target cannot proc again (damage dedup)
  assert(q.add(102,0x102,shellA)); // another target of the same shell has its own proc
  assert(q.flush(true,record)==0&&cast.empty()); // proc shell still has live pellets: no marker yet, all its pellets keep x1.5
  shellA.reset();                                // last pellet of shell A retired/hit
  assert(q.flush(true,record)==2&&cast==(std::vector<int>{101,102})&&q.empty()); // marker right after the shell, no delay
  cast.clear();
  assert(q.add(103,0x103,shellB));
  assert(q.flush(false,record)==1&&cast==(std::vector<int>{103})); // next player shell launch / epoch change: before any new pellet
  assert(!q.add(104,0,shellB)); // invalid target id
  for(int i=0;i<64;++i)assert(q.add(1000+i,0x1000+i,shellB));
  assert(!q.add(9999,0x9999,shellB)&&q.size()==64); // bounded
  q.clear();assert(q.empty()); // load/reset drops without casting on the old session
 }
 // pending cooldowns survive saving before the marker exists.
 // Restored entries have no old-session ActorHandle and resolve only on update.
 {
  CounterMarkQueue<int> q;auto shell=std::make_shared<ShellHits>(8);
  assert(q.add(101,0x101,shell));const auto ids=q.pendingIds();
  assert(ids==std::vector<std::uint32_t>{0x101});
  q.clear();for(auto id:ids)assert(q.restore(id));
  assert(q.pending(0x101)&&!q.restore(0x101)&&!q.restore(0));
  unsigned attempted=0;
  assert(q.flushEntries(true,[&](const auto& e){assert(e.restored&&e.target==0&&e.id==0x101);++attempted;return false;})==0);
  assert(attempted==1&&q.pending(0x101)); // actor/caster not ready: retry, keep claim
  assert(q.pendingIds()==ids); // another save before first eligible update is safe
  assert(q.flushEntries(true,[&](const auto& e){assert(e.restored&&e.id==0x101);return true;})==1&&q.empty());
  for(unsigned i=0;i<64;++i)assert(q.restore(i+1));
  assert(!q.restore(65)&&q.pendingIds().size()==64);q.clear();
  for(unsigned n=0;n<=256;++n){
   assert(cooldownRecordLength(1,12+n*28,n));
   for(unsigned p=0;p<=64;++p){assert(cooldownRecordLength(2,16+n*28+p*4,n,p));assert(!cooldownRecordLength(2,17+n*28+p*4,n,p));}
  }
  assert(!cooldownRecordLength(0,12,0)&&!cooldownRecordLength(3,16,0)&&!cooldownRecordLength(1,12+257*28,257));
  assert(!cooldownRecordLength(2,16+65*4,0,65)&&!cooldownRecordLength(1,16,0,1));
 }
 std::cout<<"Shotgun perks: pellet denominators, per-target cooldowns, distances, caps, motion recovery, ammo and spread boundaries passed\n";
}
