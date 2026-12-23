// consume the actual exported scope records, then validate the
// same modifiers and policy functions used by the camera and workbench.
#include "../src/ModPolicy.h"
#include "../src/ScopePolicy.h"
#include "../src/AdsPolicy.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <array>
#include <limits>

int main(int argc,char** argv){
 using namespace hazeMods;
 assert(argc==2);
 Catalog c;std::ifstream input(argv[1]);assert(input);std::string line;
 while(std::getline(input,line))parseLine(c,line);
 assert(c.valid()&&c.parts.size()==31);   // part_043   // part_039~042   // scopes 014/016 replaced by scope parts 035~037
 const std::array<std::size_t,3> scopes{*c.find("part_035"),*c.find("part_036"),*c.find("part_037")};
 // Sniper ADS mode without a part: bolt sniper rifles with a scope on the model only (Hunting Rifle, SSG-08).
 for(unsigned id:{0x1011u,0x1005u})assert(!hazeScope::supported(variants[*rowOfLocal(id)])&&hazeScope::supported(variants[*rowOfLocal(id)],true));
 for(unsigned id:{0x1012u,0x102Cu})assert(hazeScope::supported(variants[*rowOfLocal(id)]));
 assert(!hazeScope::supported(variants[*rowOfLocal(0x100F)]));   // VSS: built-in PSO, never the sniper mode
 unsigned testedDMRs=0,testedSRs=0;
 for(std::size_t row=0;row<hazeRegistry::originals;++row){
  const auto& gun=variants[row];if(hazeRegistry::retired(gun.id))continue;
  const unsigned originalClass=gun.cal;
  const float base=1.5f;
  for(auto index:scopes){
   const auto& part=c.parts[index];
   if(!part.allowed[row])continue;
   assert(gun.cal==3||gun.cal==4);
   Loadout instanceA,instanceB;
   assert(canInstall(c,instanceA,row,part.id)==Refusal::none);
   instanceA.parts[static_cast<std::size_t>(part.slot)]=static_cast<std::int16_t>(index);
   auto a=combine(c,effective(c,instanceA,row)),b=combine(c,effective(c,instanceB,row));assert(a&&b);
   resolveClassZoom(*a,row);resolveClassZoom(*b,row);   // as the runtime does per gun
   const float want=gun.cal==4?8.f:6.f;
   assert(adsMagnification(base,*a)==want&&adsMagnification(base,*b)==base);
   assert(hazeADS::totalZoom(adsMagnification(base,*a),0)==want);
   instanceA.parts[static_cast<std::size_t>(Slot::mount)]=none;
   auto removed=combine(c,effective(c,instanceA,row));assert(removed);resolveClassZoom(*removed,row);assert(adsMagnification(base,*removed)==base);
   assert(gun.cal==originalClass);
   assert(a->sniperScope&&!b->sniperScope&&hazeScope::supported(gun,a->sniperScope));
   if(gun.cal==3){assert(!hazeScope::supported(gun));++testedDMRs;}else ++testedSRs;
   hazeScope::Settings settings;settings.enabled=false;
   assert(!settings.enabled&&hazeADS::totalZoom(adsMagnification(base,*a),0)==want);
   for(unsigned flags=0;flags<64;++flags)
    assert(hazeScope::eligible(flags&1,flags&2,flags&4,flags&8,flags&16,flags&32)==(flags==47));
   auto disabled=c;disabled.parts[index].usable=false;
   instanceA.parts[static_cast<std::size_t>(Slot::mount)]=static_cast<std::int16_t>(index);
   auto inactive=combine(disabled,effective(disabled,instanceA,row));assert(inactive);resolveClassZoom(*inactive,row);
   assert(adsMagnification(base,*inactive)==base&&!inactive->sniperScope);
  }
 }
 assert(testedDMRs==13&&testedSRs==5);   // 035/036: EBR, G28, Barrett, SCAR-H, G3SG1, M16A4 + L118A2, SSG-08; 037: SVD + Mosin
 // with the instance scope flag every class gets the overlay (overlay only: the class, damage,
 // spread and animation stay); without it only the bolt snipers' built-in scopes.
 for(const auto& gun:variants)if(gun.cal!=3&&gun.cal!=4&&!hazeGun::retired(gun.id)&&!hazeGun::removed(gun.id))assert(hazeScope::supported(gun,true)&&!hazeScope::supported(gun));
 Modifiers mixed;mixed.adsZoom=8.f;mixed.percent[static_cast<std::size_t>(Field::adsZoom)]=25.f;
 assert(adsMagnification(6,mixed)==10); // fixed then percentage
 mixed.adsZoom=100.f;assert(adsMagnification(6,mixed)==20);
 mixed.adsZoom=-2.f;assert(adsMagnification(6,mixed)==1);
 mixed.adsZoom=std::numeric_limits<float>::quiet_NaN();assert(adsMagnification(6,mixed)==6);
 assert(adsMagnification(std::numeric_limits<float>::quiet_NaN(),{})==1.25f);
 std::cout<<"scope modifier checks passed: DMR="<<testedDMRs<<" SR="<<testedSRs<<"\n";
}
