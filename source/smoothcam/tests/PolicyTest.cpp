#include "../src/Policy.h"
#include "../src/ReticlePolicy.h"
#include <bit>
#include <iostream>
#include <limits>

int main(){
 using namespace hazeCrosshair;
 // Every gun remains registered once; no subtype can escape common aiming.
 if(allWeapons.size()!=50||allWeapons.back()!=0x1031)return 1;
 for(std::size_t i=0;i<allWeapons.size();++i){
  if(!allWeapons[i])return 2;
  for(std::size_t j=0;j<i;++j)if(allWeapons[i]==allWeapons[j])return 3;
 }
 // Old configuration/capability combinations must all remain retired.
 for(unsigned mask=0;mask<512;++mask)
  if(precision(mask&1,mask&2,mask&4,mask&8,mask&16,mask&32,mask&64,mask&128,mask&256))return 4;
 if(retiredPrecisionEnabled()||retiredFlightCapability()!=0)return 5;
 // Native LMB cannot add a second zoom state within any common ADS context.
 for(bool original:{false,true})for(bool aiming:{false,true})
  if(scopedADSBowDrawn(original,42,42,true,true,true,aiming)!=aiming)return 6;
 // NPC/1P/other gun/feature-disabled contexts preserve the original result.
 for(bool original:{false,true})for(unsigned mask=0;mask<8;++mask)
  if(mask!=7&&scopedADSBowDrawn(original,42,42,mask&1,mask&2,mask&4,!original)!=original)return 7;
 for(bool original:{false,true})
  if(scopedADSBowDrawn(original,0,42,true,true,true,!original)!=original||
     scopedADSBowDrawn(original,42,43,true,true,true,!original)!=original)return 8;
 for(auto gun:allWeapons)for(bool original:{false,true})for(bool aiming:{false,true})
  if(scopedADSBowDrawn(original,gun,gun,true,true,true,aiming)!=aiming)return 9;
 // Preserve existing style IDs and admit five nonduplicate former3D symbols.
 static_assert(hazeReticleStyle::count==14&&hazeReticleStyle::maximum==13);   // N2: 13 = T crosshair
 for(unsigned style=0;style<hazeReticleStyle::count;++style)
  if(hazeReticleStyle::clean(style)!=style)return 10;
 if(hazeReticleStyle::clean(14)!=13||hazeReticleStyle::clean(std::numeric_limits<unsigned>::max())!=13)return 11;
 for(float scale:{.5f,1.f,3.f,5.f,10.f})if(hazeReticleStyle::cleanScale(scale)!=scale)return 12;
 if(hazeReticleStyle::cleanScale(10.1f)!=10.f||hazeReticleStyle::cleanScale(.4f)!=.5f||
    hazeReticleStyle::cleanScale(std::numeric_limits<float>::quiet_NaN())!=1.f||
    hazeReticleStyle::cleanScale(std::numeric_limits<float>::infinity())!=1.f)return 13;
 // Every guard and action must match the exact player-Haze aiming scope. In
 // particular, user-defined groups and other owners keep their original view.
 for(unsigned mask=0;mask<256;++mask)for(unsigned action=0;action<32;++action){
  const bool actual=useOrdinaryAimOffsets(mask&1,mask&2,mask&4,mask&8,mask&16,mask&32,mask&64,mask&128,action);
  if(actual!=(mask==127&&action==10))return 14;
 }
 if(useOrdinaryAimOffsets(true,true,true,true,true,true,true,false,std::numeric_limits<unsigned>::max()))return 15;
 const auto bits=[](const AimOffsetVector& value){return std::bit_cast<std::array<std::uint32_t,4>>(value);};
 // Standing/sneaking preset distances and FOVs remain selectable; only the
 // two bow-aim components change. Signed zero in the other fields survives.
 for(float zoom:{-30.f,0.f,5.f,600.f})for(float fov:{-5.f,0.f,15.f}){
  AimOffsetVector offsets{-0.f,77.f,1.234567f,-11.f};const auto before=bits(offsets);
  if(!replaceAimOffsets(offsets,zoom,fov))return 16;
  const auto after=bits(offsets);
  if(after[0]!=before[0]||after[2]!=before[2]||
     after[1]!=std::bit_cast<std::uint32_t>(zoom)||after[3]!=std::bit_cast<std::uint32_t>(fov))return 17;
 }
 // Invalid baseline or original results must not leave a partial replacement.
 for(float bad:{std::bit_cast<float>(std::uint32_t{0x7FC00123}),
                std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}){
  for(bool badZoom:{false,true}){
   AimOffsetVector offsets{40.f,5.f,-10.f,-5.f};const auto before=bits(offsets);
   if(replaceAimOffsets(offsets,badZoom?bad:-30.f,badZoom?0.f:bad)||bits(offsets)!=before)return 18;
  }
  for(unsigned field=0;field<4;++field){
   AimOffsetVector offsets{40.f,5.f,-10.f,-5.f};
   if(field==0)offsets.side=bad;else if(field==1)offsets.zoom=bad;
   else if(field==2)offsets.up=bad;else offsets.fov=bad;
   const auto before=bits(offsets);
   if(replaceAimOffsets(offsets,-30.f,0.f)||bits(offsets)!=before)return 19;
  }
 }
 std::cout<<"PASS:"<<allWeapons.size()<<" unique slots use common aim policy; all512 retired3D combinations false; common ADS-ready preserves NPC/1P/other weapons;14 stable centered styles;8192 aim-offset scopes; zoom/FOV replacement preserves side/up and rejects invalid values\n";
}
