#include "../src/ScopePolicy.h"
#include <cassert>
#include <set>
#include <sstream>
#include <iostream>
int main(){
 using namespace hazeScope;
 // The retained row table also contains retired/removed compatibility slots.
 // Test the current selectable base guns. L118A2 and Mosin now require a scope
 // part; Hunting Rifle and SSG-08 retain their built-in scope.
 std::set<unsigned> ids;
 for(const auto& v:variants)
  if(!hazeGun::removed(v.id)&&!hazeGun::retired(v.id)&&supported(v))ids.insert(v.id);
 assert((ids==std::set<unsigned>{0x1012,0x102c}));
 for(unsigned id:{0x1005u,0x1011u}){
  const auto found=std::find_if(variants.begin(),variants.end(),[&](const auto& v){return v.id==id;});
  assert(found!=variants.end()&&!supported(*found)&&supported(*found,true));
 }
 for(unsigned flags=0;flags<64;++flags)
  assert(eligible(flags&1,flags&2,flags&4,flags&8,flags&16,flags&32)==(flags==47));
 for(auto wh:{std::pair{1920.f,1080.f}, {1920.f,1200.f},{3440.f,1440.f},{5120.f,1440.f}})
  for(float size:{40.f,70.f,95.f}){
   auto l=layout(11,17,wh.first,wh.second,size);
   assert(l.x==11+wh.first/2&&l.y==17+wh.second/2);
   assert(std::abs(l.diameter-std::min(wh.first,wh.second)*size/100)<.01);
  }
 Settings s;assert(s.enabled&&s.style==0&&s.size==70&&s.mask==100&&s.opacity==100&&s.reticle==100);
 std::istringstream defaults("[Other]\nfViewSize=95\n[SniperScope]\nfViewSize=40\niStyle=4\nfReticleSize=200\nfMaskOpacity=0\n");read(defaults,s);
 assert(s.size==40&&s.style==4&&s.reticle==200&&s.mask==0);
 std::istringstream saved("\xef\xbb\xbf[SniperScope]\n bEnabled=0 ; saved\nfViewSize=95\nfReticleOpacity=50\n[Other]\niStyle=1");read(saved,s);
 assert(!s.enabled&&s.size==95&&s.opacity==50&&s.style==4);
 auto valid=s;std::istringstream bad("[SniperScope]\nbEnabled=2\niStyle=6\niStyle=1.5\nfViewSize=nan\nfViewSize=1e99\nfViewSize=96\nfMaskOpacity=-1\nfReticleSize=201\nfReticleOpacity=25junk\n");read(bad,s);assert(s==valid);
 std::cout<<"scope policy: current base/part eligibility, 64 visibility states, 12 layouts, defaults/override/invalid settings passed\n";
}
