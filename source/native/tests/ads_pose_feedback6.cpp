#include "../src/DmrPosePolicy.h"
#include "../src/FirePolicy.h"
#include <cassert>
int main(){
 // FP preparation must survive the next Update, but never cross a camera switch.
 for(const auto& g:variantDefaults)if(hazePose::hipView(0,g.id)){
   hazePose::PreparationGate pending;
   assert(pending.defer(g.id,3,10,false,0));
   assert(pending.acceptsView(0));
   assert(!pending.acceptsView(9));
   assert(pending.defer(g.id,3,10,true,0));
   assert(!pending.defer(g.id,3,11,true,0));
   assert(pending.weapon==0);
 }
 // FP DMR/sniper posture leases, excluding Akimbo and unrelated cameras.
 for (const auto& gun:variantDefaults) {
   if(hazeGun::retired(gun.id))continue;
   assert(hazePose::hipView(0,gun.id)==(hazePose::isDmr(gun.id)||hazePose::isSniper(gun.id)));
   assert(hazePose::hipView(9,gun.id)==hazePose::hipPose(gun.id));
   assert(hazePose::adsReadyView(0,gun.id)==!hazeGun::akimbo(gun.id));
   assert(hazePose::adsReadyView(9,gun.id)==(!hazeGun::akimbo(gun.id)&&!hazePose::keepsIdlePose(gun.id)));
   for(int camera:{1,2,3,4,5,6,7,8,10}) {
     assert(!hazePose::hipView(camera,gun.id));
     assert(!hazePose::holdView(camera,gun.id));
     assert(!hazePose::adsReadyView(camera,gun.id));
   }
 }

 // pistols and revolvers (0x1007..0x1028) prepare the hip shot like DMRs.
 for(unsigned id:{0x100Au,0x100Eu,0x100Fu,0x1010u,0x1017u,0x1020u,0x1022u,0x102Du,0x1005u,0x1006u,0x1011u,0x1012u,0x102Cu,
                  0x1007u,0x1008u,0x1009u,0x1019u,0x1021u,0x1028u}){
  hazePose::PreparationGate gate;
  assert(gate.defer(id,7,10,false)); // neutral -> prepare before consuming tap
  assert(gate.defer(id,7,10,true)); // no update yet; preparation is not a pose proof
  assert(!gate.defer(id,7,11,true)); // one actor animation update -> launch
  assert(gate.weapon==0);
  assert(!gate.defer(id,7,12,true)); // ready/ADS follow-up has no new delay
  assert(gate.defer(id,7,13,false));
  gate.clear(); // reload/menu/dodge/holster invalidates unlaunched tap
  assert(!gate.defer(id,7,14,true));
  assert(gate.defer(id,7,15,false));
  assert(gate.defer(id,8,15,false)); // stale input epoch must not approve next session
  assert(!gate.defer(id,8,16,true));
  // The actual integration must preserve a quick tap before the native shot
  // reservation and consume it once only after the next actor update.
  ufg::Trigger trigger;
  trigger.input(true,true,true);trigger.input(false,true,true);
  bool pendingPose=gate.defer(id,8,20,false);
  assert(pendingPose&&!trigger.wants(ufg::FireMode::semi,false,!pendingPose));
  assert(trigger.tap);
  trigger.advance(1.0/60);
  pendingPose=gate.defer(id,8,21,true);
  assert(!pendingPose&&trigger.wants(ufg::FireMode::semi,false,!pendingPose));
  assert(!trigger.wants(ufg::FireMode::semi,false,true)); // never replay tap
  trigger.input(true,true,true);gate.defer(id,8,22,false);
  trigger.clear();gate.clear(); // menu/reload cancels preparation and shot together
  assert(!trigger.wants(ufg::FireMode::semi,false,true));
 }
 hazePose::PreparationGate gate;
 assert(!gate.defer(0x801,1,1,false)); // automatic unchanged
 assert(!gate.defer(0x1002,1,1,false)); // id outside the gun table unchanged
 for(unsigned id:{0x1007u,0x1008u,0x1009u,0x1019u,0x1021u,0x1028u}){ // pistols: 1 s click-down hold, not prolonged by LMB
  hazePose::Hold hold;assert(hazePose::isPistol(id)&&hazePose::hipPose(id)&&!hazePose::isAutomatic(id));
  hold.shot(id);assert(hold.remaining==1.0&&hold.advance(.99,id,true,true));
  assert(!hold.advance(.02,id,true,true));
  hold.shot(id);assert(!hold.advance(.01,id,false,false)); // reload/dodge removes hold
  assert(!hold.cycleCompleted(id)); // no bolt rearm for pistols
 }
 assert(!gate.defer(0x101B,1,1,false)); // pump unchanged
 for(unsigned id:{0x1005u,0x1006u,0x1011u,0x1012u,0x102Cu}){
  hazePose::Hold hold;
  hold.shot(id);
  assert(!hold.advance(.2,id,false,false)); // bolt removes ready layer
  assert(hold.cycleCompleted(id));
  assert(hold.remaining==1.0&&hold.weapon==id);
  assert(hold.advance(.4,id,true,false));
  assert(hold.advance(.59,id,true,true));
  assert(!hold.advance(.011,id,true,true)); // LMB does not prolong completed bolt hold
  hold.cycleCompleted(id);
  assert(!hold.advance(.01,0x100A,true,false)); // equip changes remove hold
  hold.cycleCompleted(id);
  assert(!hold.advance(.01,id,false,false)); // new reload/dodge removes hold
 }
 for(unsigned id:{0x100Au,0x801u,0x1002u,0x101Bu,0x9999u}){
  hazePose::Hold hold;
  assert(!hold.cycleCompleted(id));
  assert(hold.remaining==0&&hold.weapon==0);
 }
}
