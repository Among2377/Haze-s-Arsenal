#include "../src/AimPolicy.h"
#include "../src/DmrPosePolicy.h"
#include "../src/GunInputPolicy.h"
#include <cassert>
#include <limits>
int main(){
 {   // follow-up 2: the profile overloads - id = base row; an instance class / action change moves the pose
  for(const auto& g:variantDefaults){const auto p=hazePose::profileOf(g.id);
   assert(hazePose::hipPose(p)==hazePose::hipPose(g.id)&&hazePose::supported(p)==hazePose::supported(g.id)&&
          hazePose::hipView(0,p)==hazePose::hipView(0,g.id)&&hazePose::hipView(9,p)==hazePose::hipView(9,g.id)&&
          hazePose::adsReadyView(9,p)==hazePose::adsReadyView(9,g.id)&&hazePose::isAutomatic(p)==hazePose::isAutomatic(g.id));}
  auto ar=hazePose::profileOf(0x101F);ar.cls=3;ar.automatic=false;   // an AR instance turned DMR / semi
  assert(hazePose::hipPose(ar)&&hazePose::hipView(0,ar)&&hazePose::supported(ar));
  auto dmr=ar;dmr.cls=0;dmr.automatic=true;assert(!hazePose::hipPose(dmr)&&hazePose::supported(dmr)&&!hazePose::hipView(0,dmr));
  auto mini=hazePose::profileOf(0x1030);mini.cls=3;assert(hazePose::keepsIdlePose(mini)&&!hazePose::supported(mini));   // Minigun idle kept
  hazePose::Hold h;h.shot(7,ar);assert(h.weapon==7&&h.remaining==1.0&&h.advance(.1,7,ar,true,false));
  h.clear();h.shot(7,dmr);assert(h.remaining==1.5);
  hazePose::PreparationGate gate;assert(gate.defer(7,ar,1,1,false,0)&&gate.acceptsView(0));
  auto owned=dmr;assert(!hazePose::hipPose(owned));owned.owned=true;   // trial: an AR (class 0, automatic) press owned
  assert(hazePose::hipPose(owned)&&hazePose::hipView(9,owned)&&!hazePose::hipView(0,owned)&&hazePose::supported(owned));
  h.clear();h.shot(7,owned);assert(h.remaining==1.5);
  owned.akimbo=true;assert(!hazePose::hipPose(owned));
 }
 using namespace ufg::aim;
 for(unsigned state=0;state<14;++state)for(bool own:{false,true})for(bool owner:{false,true}){
  assert(eligible(true,own,state,owner)==(own&&!owner&&(state==0||state==9)));
  assert(!eligible(false,own,state,owner));
 }
 // FP muzzle parallax is resolved before spread, including both akimbo hands.
 for(float distance:{20.f,100.f,10000.f})for(float side:{-16.f,16.f}){
  auto s=solve({0,0,90},{0,1,0},{side,25,82},distance);assert(s);
  assert(s->converged==(distance>30.f));
  if(s->converged){
   Vec dir{std::cos(s->pitch)*std::sin(s->yaw),std::cos(s->pitch)*std::cos(s->yaw),-std::sin(s->pitch)};
   auto hit=Vec{side,25,82}+dir*((distance-25)/dir.y);
   assert(std::abs(hit.x)<.003f&&std::abs(hit.z-90)<.003f);
  }
 }
 for(float distance:{100.f,500.f,3000.f,10000.f})for(float offset:{-30.f,0.f,30.f}){
  Vec muzzle{offset,30,70},target{25,distance,80};
  auto aim=worldTarget(muzzle,target,{0,1,0});assert(aim&&aim->converged);
  Vec direction{std::cos(aim->pitch)*std::sin(aim->yaw),std::cos(aim->pitch)*std::cos(aim->yaw),-std::sin(aim->pitch)};
  auto hit=muzzle+direction*((target.y-muzzle.y)/direction.y);
  assert(std::hypot(hit.x-target.x,hit.z-target.z)<.003f);
 }
 assert(!worldTarget({0,30,70},{0,0,70},{0,1,0})); // wall behind muzzle
 assert(!worldTarget({0,30,70},{0,32,70},{0,1,0})); // tiny/unsafe near origin
 assert(!worldTarget({0,0,0},{1,100,1},{0,0,0}));
 assert(!worldTarget({0,0,0},{1,std::numeric_limits<float>::quiet_NaN(),1},{0,1,0}));
 for(unsigned weapon:{0x100Au,0x100Eu,0x100Fu,0x1010u,0x1017u,0x1020u,0x1022u,0x102Du,0x1005u,0x1006u,0x1011u,0x1012u,0x102Cu}){
  hazePose::Hold hold;hold.shot(weapon);
  ufg::GunInputContext context;context.observe(0xCC000000|weapon,3);
  ufg::ReleasedAimCleanup cleanup;assert(cleanup.arm(context,9,false));
  // Native release cleanup cannot immediately end the post-shot ready pose.
  for(int i=0;i<9;++i){
   assert(hold.advance(.1,weapon,true,true));
   assert(cleanup.advance(.1,context,9,false,hold.remaining>0,true,true,9)==ufg::ReleasedAimCleanup::Result::none);
  }
  assert(!hold.advance(.101,weapon,true,true)); // holding LMB does not extend a single-shot pose
  assert(cleanup.advance(.05,context,9,false,false,true,true,9)==ufg::ReleasedAimCleanup::Result::none);
  assert(cleanup.advance(.051,context,9,false,false,true,true,9)==ufg::ReleasedAimCleanup::Result::stopGraph);
  hold.shot(weapon);assert(!hold.advance(.01,weapon,false,false)); // reload/bolt/dodge ends pose
  hold.shot(weapon);assert(!hold.advance(.01,0x9999,true,false)); // equip switch
 }
}
