#pragma once
#include "BallisticPolicy.h"
#include "ModPolicy.h"
#include <algorithm>
#include <cmath>
#include <optional>

// read-only, standing/stationary workbench values. This policy
// does not enter the shot path or advance the real gun's bloom, perks or timers.
namespace hazeWorkbenchStats {
struct Damage {double base=0,total=0;};
inline std::optional<Damage> damage(float weapon,float ammo,const hazeMods::Modifiers& mods,float passiveBonus){
 if(!std::isfinite(weapon)||!std::isfinite(ammo)||!std::isfinite(passiveBonus)||weapon<0||ammo<0||passiveBonus<0)return std::nullopt;
 const double raw=static_cast<double>(weapon)+ammo;
 const double total=raw*hazeMods::damageMultiplier(weapon,ammo,mods)*(1.0+passiveBonus);
 return std::isfinite(total)&&total>=0?std::optional<Damage>{{raw,total}}:std::nullopt;
}
inline ufg::GunTuning modifiedTuning(ufg::GunTuning g,const hazeMods::Modifiers& mods){
 // Same authored-value order as Ballistics::launch. Maximum cannot be lower
 // than the modified base before the independent ADS floor/cap factors apply.
 g.spread*=mods.multiplier(hazeMods::Field::spread);
 g.recovery*=mods.multiplier(hazeMods::Field::recovery);
 g.maximum=std::max(g.spread,g.maximum*mods.multiplier(hazeMods::Field::maxSpread));
 g.bloom*=mods.multiplier(hazeMods::Field::bloom);
 return g;
}
struct Spread {double base=0,maximum=0,bloom=0,recovery=0;};
inline std::optional<Spread> spread(const ufg::GunTuning& g,float baseScale,float maxScale,float finalScale){
 for(float v:{g.spread,g.maximum,g.bloom,g.recovery,baseScale,maxScale,finalScale})
  if(!std::isfinite(v)||v<0)return std::nullopt;
 const double cap=g.maximum*static_cast<double>(maxScale);
 const double floor=std::min(cap,std::min(g.maximum,g.spread)*static_cast<double>(baseScale));
 return Spread{floor*finalScale,cap*finalScale,g.bloom*finalScale,g.recovery*finalScale};
}
inline std::optional<double> rate(Variant v,double automaticRPM,const hazeMods::Modifiers& mods,const hazeShotgun::ShotgunSpec* shotgun){
 if(shotgun)v.mode=shotgun->action==hazeShotgun::ActionType::Automatic?ufg::FireMode::automatic:ufg::FireMode::semi;
 if(!std::isfinite(automaticRPM)||automaticRPM<=0)return std::nullopt;
 const double interval=shotInterval(v,automaticRPM);
 if(!std::isfinite(interval)||interval<=0)return std::nullopt;
 const double result=60.0/interval*std::max(.05f,mods.multiplier(hazeMods::Field::rpm));
 return std::isfinite(result)?std::optional<double>{result}:std::nullopt;
}
struct Movement {float normal=100,aimed=100;};
// base = the gun's equip movement points (added like the parts' move_speed, the same clamp as the runtime).
inline Movement movement(const hazeMods::Modifiers& mods,float reduction,float base=0.f){
 if(!std::isfinite(base))base=0.f;
 const float normal=std::clamp(base+mods.percent[static_cast<std::size_t>(hazeMods::Field::moveSpeed)],-90.f,200.f);
 const float aimed=std::clamp(base+mods.percent[static_cast<std::size_t>(hazeMods::Field::moveSpeed)]+
     mods.percent[static_cast<std::size_t>(hazeMods::Field::adsMoveSpeed)],-90.f,200.f);
 return {100.f+normal,(100.f+aimed)*(1.f-std::clamp(reduction,0.f,.95f))};
}
}
