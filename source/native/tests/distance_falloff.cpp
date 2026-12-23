#include "../src/DistanceFalloffCatalog.h"
#include "../src/ShotgunCatalog.h"
#include <cassert>
#include <limits>
#include <iostream>
int main(){
 using namespace hazeShotgun;
 auto check=[](const FalloffSpec& s,double feetValue,double expected){
  auto actual=damageFalloff(s,feet(feetValue));assert(actual&&std::abs(*actual-expected)<1e-9);
 };
 unsigned tested=0;
 for(const auto& row:hazeDistance::catalog){
  assert(!hazeShotgun::specification(row.profile));
  const auto& f=row.spec;assert(validFalloff(f));
  assert(f.start.value==feet(100).value&&f.end.value==feet(150).value);
  assert(f.minimum.value==.5||f.minimum.value==.7);
  check(f,0,1);check(f,99.9,1);check(f,100,1);
  check(f,125,(1+f.minimum.value)/2);check(f,150,f.minimum.value);check(f,1000,f.minimum.value);
  assert(!damageFalloff(f,{-1}));assert(!damageFalloff(f,{std::numeric_limits<double>::quiet_NaN()}));
  assert(!damageFalloff(f,{std::numeric_limits<double>::infinity()}));
  double prev=1;for(unsigned n=0;n<=2000;++n){auto v=*damageFalloff(f,feet(n/10.));assert(v<=prev+1e-12);assert(v>=f.minimum.value);prev=v;}
  ++tested;
 }
 // Actual category examples: AR, both MG, SMG, pistol, revolver and akimbo.
 for(auto id:{0x801u,0x102eu,0x1030u})assert(hazeDistance::specification(id)->minimum.value==.7);
 for(auto id:{0x1019u,0x1021u,0x1031u})assert(hazeDistance::specification(id)->minimum.value==.5);
 assert(!hazeDistance::specification(0x101au)); // AA12 remains on pellet path.
 assert(!hazeDistance::specification(0x1005u)); // Bolt sniper.
 assert(!hazeDistance::specification(0x1011u)); // DMR.
 assert(!hazeDistance::specification(0xffffffffu));
 check(rem870.falloff,40,1);check(rem870.falloff,60,.75);check(rem870.falloff,80,.5);
 check(aa12.falloff,30,1);check(aa12.falloff,55,.7);check(aa12.falloff,80,.4);
 std::cout<<"Distance profiles verified: "<<tested<<"; boundaries, invalid distances, monotonicity, shotgun exclusions preserved\n";
}
