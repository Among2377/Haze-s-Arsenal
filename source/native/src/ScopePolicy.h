#pragma once
#include "Variants.h"
#include "GunTraits.h"
#include "AdsProfile.h"
#include <istream>
#include <algorithm>
namespace hazeScope {
// SniperScope.swf carries r0..r5 (06 = PSO Rangefinder).
inline constexpr unsigned styleCount=6;
struct Settings {
 bool enabled=true; unsigned style=0;
 float size=70,mask=100,opacity=100,reticle=100;
 bool operator==(const Settings&)const=default;
};
// sniper rifles whose base model carries no scope (Mosin Nagant iron sights, L118A2 with its scope
// always hidden) use the sniper ADS mode only with a scope part, like DMRs. Hunting Rifle / SSG-08 keep their built-in scope.
inline bool needsScopePart(unsigned id){return hazeGun::scopePart(id);}   // gun_table.json trait scopePart
inline bool supported(const Variant& v,bool instanceScope=false){
 // The retained pre-0.99.4 Winchester slot is deliberately not selectable.
 // A DMR scope grants the overlay only, never sniper damage/spread/animation.
 if(v.cal==4&&v.mode==ufg::FireMode::bolt&&!hazeGun::retired(v.id))return !needsScopePart(v.id)||instanceScope;
 // any other gun class / action (DMR as
 // before, now also AR, SMG, pistol, shotgun, non-bolt sniper, pack guns) gets the overlay from an instance scope flag.
 return instanceScope&&!hazeGun::retired(v.id)&&!hazeGun::removed(v.id);
}
// `first` - the overlay is shown in first person (was third person).
inline bool eligible(bool gameplay,bool drawn,bool first,bool ads,bool busy,bool supportedWeapon){
 return gameplay&&drawn&&first&&ads&&!busy&&supportedWeapon;
}
struct Layout {float x,y,diameter;};
inline Layout layout(float left,float top,float width,float height,float percent){
 return {left+width*.5f,top+height*.5f,std::min(width,height)*std::clamp(percent,40.f,95.f)*.01f};
}
inline void read(std::istream& in,Settings& s){
 std::string line;bool section=false;
 while(std::getline(in,line)){
  auto t=hazeADS::trim(line);if(t.starts_with("\xEF\xBB\xBF"))t.remove_prefix(3);
  t=hazeADS::trim(t.substr(0,t.find_first_of(";#")));if(t.empty())continue;
  if(t.front()=='['){section=t=="[SniperScope]";continue;}if(!section)continue;
  auto eq=t.find('=');if(eq==t.npos)continue;
  auto key=hazeADS::trim(t.substr(0,eq)),value=hazeADS::trim(t.substr(eq+1));float v=0;
  auto p=std::from_chars(value.data(),value.data()+value.size(),v);
  if(p.ec!=std::errc{}||p.ptr!=value.data()+value.size()||!std::isfinite(v))continue;
  if(key=="bEnabled"&&(v==0||v==1))s.enabled=v!=0;
  if(key=="iStyle"&&v>=0&&v<styleCount&&std::floor(v)==v)s.style=unsigned(v);   // 06 PSO Rangefinder
  if(key=="fViewSize"&&v>=40&&v<=95)s.size=v;
  if(key=="fMaskOpacity"&&v>=0&&v<=100)s.mask=v;
  if(key=="fReticleOpacity"&&v>=0&&v<=100)s.opacity=v;
  if(key=="fReticleSize"&&v>=50&&v<=200)s.reticle=v;
 }
}
}
