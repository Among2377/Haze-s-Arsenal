#include "HudModel.h"
#include "SettingsPolicy.h"
#include "AdsPolicy.h"
#include "../../marksmanship/src/MovementPolicy.h"
#include "../../smoothcam/src/BoltGeometry.h"
#include <cassert>
#include <array>
#include <limits>
int main(){
 // Same effective modifier composes with other speed bonuses, no cumulative
 // stored mutation, and disappears immediately on ADS exit.
 for(float original:{50.f,100.f,120.f,250.f})for(int n=0;n<1000;++n){
  assert(std::abs(haze::marksmanship::adsSpeedValue(original,true)/original-.4f)<1e-6);
  assert(haze::marksmanship::adsSpeedValue(original,false)==original);
 }
 assert(std::abs(haze::marksmanship::adsSpeedValue(0,true)-40.f)<1e-4f);
 assert(std::isnan(haze::marksmanship::adsSpeedValue(std::numeric_limits<float>::quiet_NaN(),true)));
 assert(ufg::reserveAmmo(30,40)==10);
 int loaded=30,total=40;
 for(int shot=0;shot<30;++shot){--loaded;--total;assert(ufg::reserveAmmo(loaded,total)==10);}
 loaded=10;assert(ufg::reserveAmmo(loaded,total)==0); // reload consumes no inventory
 assert(ufg::reserveAmmo(30,8)==0&&ufg::reserveAmmo(0,80)==80&&ufg::reserveAmmo(40,90)==50);
 std::array<float,34> packet{1,1,4,12,1,.92f,1,1,1,0,47,0,1,1,1,1,0,0,1,1,1,1,1,1,1,1,0,5,0,7,1};
 for(int hip=0;hip<5;++hip)for(int ads=0;ads<5;++ads)for(int bolt=0;bolt<5;++bolt){
  packet[31]=float(hip);packet[32]=float(ads);packet[33]=float(bolt);assert(ufg::settingsReady(packet));
  hazeADS::Reticles r{{1,1.f,unsigned(hip)},{5,1.5f,unsigned(ads)}};
  assert(r.select(false).color==hip&&r.select(true).color==ads);
 }
 for(int i=31;i<34;++i)for(float invalid:{-1.f,5.f,.1f,std::numeric_limits<float>::quiet_NaN()}){
  auto bad=packet;bad[i]=invalid;assert(!ufg::settingsReady(bad));
 }
 for(unsigned shape=1;shape<=6;++shape){
  auto white=hazeBoltShape::geometry(shape,0);
  for(unsigned color=0;color<5;++color){
   auto tint=hazeBoltShape::geometry(shape,color);auto rgb=hazeReticle::color(color);
   assert(tint.size()==white.size()&&!tint.empty());
   for(size_t i=0;i<tint.size();++i){auto a=white[i],b=tint[i];
    assert(a.x==b.x&&a.y==b.y&&a.z==b.z&&a.a==b.a);
    assert(b.r==a.r*rgb.r&&b.g==a.g*rgb.g&&b.b==a.b*rgb.b);
   }
  }
 }
}
