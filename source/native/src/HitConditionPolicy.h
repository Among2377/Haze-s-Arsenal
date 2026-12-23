#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

// Read-only condition foundations for future perk/effect predicates
//. Pure: no game types. Nothing here changes damage, flags,
// AI, attack, stagger or Poise state; it only classifies values Haze already has.
namespace hazeHit {
enum class Tri:std::uint8_t{unknown,no,yes};

// ---- worn items on the hit part -------------------------------------------
// Per biped slot (30..61): bit cloth/light/heavy of actually worn, non-skin items.
inline constexpr std::uint8_t wornCloth=1,wornLight=2,wornHeavy=4;
enum class Coverage:std::uint8_t{unknown,none,present};
enum class ArmorClass:std::uint8_t{unknown,none,cloth,light,heavy,mixed};
struct Wear{Coverage coverage=Coverage::unknown;ArmorClass armor=ArmorClass::unknown;Tri isArmor=Tri::unknown;};
// CIF positive slot numbers -> bit (slot-30). Default/invalid numbers are ignored,
// so "no linked slot" stays unknown instead of becoming bare skin.
template<class Slots>constexpr std::uint32_t slotMask(const Slots& slots){
 std::uint32_t mask=0;
 for(int s:slots)if(s>=30&&s<=61)mask|=std::uint32_t{1}<<(s-30);
 return mask;
}
// known=false: no inventory data. mask=0: CIF gave no anatomical slot (Default,
// Extra, missing mapping). Both are unknown, never "none".
constexpr Wear wear(bool known,std::uint32_t mask,const std::array<std::uint8_t,32>& slots){
 if(!known||!mask)return {};
 std::uint8_t bits=0;
 for(unsigned i=0;i<32;++i)if(mask>>i&1u)bits|=slots[i];
 if(!bits)return {Coverage::none,ArmorClass::none,Tri::no};
 const bool cloth=bits&wornCloth,light=bits&wornLight,heavy=bits&wornHeavy;
 const int kinds=int(cloth)+int(light)+int(heavy);
 if(kinds>1)return {Coverage::present,ArmorClass::mixed,Tri::unknown};
 if(cloth)return {Coverage::present,ArmorClass::cloth,Tri::no};
 return {Coverage::present,light?ArmorClass::light:ArmorClass::heavy,Tri::yes};
}

// ---- engine block result ----------------------------------------------------
// Location (hit near a shield/weapon) and the engine's block decision are
// independent; this only reads the HitData flags recorded by the engine.
enum class Block:std::uint8_t{none,shield,weapon};
constexpr Block block(bool blockedFlag,bool blockWithWeaponFlag){
 return blockWithWeaponFlag?Block::weapon:blockedFlag?Block::shield:Block::none;
}

// ---- critical -----------------------------------------------------------------
// User decision "둘 다 보존": raw flags are kept; engineCritical follows CIF
// (kCritical && !kIgnoreCritical); legacyEngineCritical is Haze's existing test
// (kCritical only, which also gates Haze's own sniper roll). Haze's own critical
// never sets an engine flag, so a flag-only test would miss it.
struct Critical{
 bool flag=false,ignore=false,custom=false,customKnown=false;
 constexpr bool legacyEngine()const{return flag;}
 constexpr bool engine()const{return flag&&!ignore;}
 constexpr bool resolved()const{return legacyEngine()||custom;}
 constexpr bool resolvedCif()const{return engine()||custom;}
};

// ---- damage stages ------------------------------------------------------------
// Named stages of the SAME pending HitData.totalDamage, before the engine applies
// health. None of them is an actual health-loss measurement. NaN = not reached in
// this call order (Haze hit hook and CIF PreHit share one engine call site and
// either may be outermost).
enum class Stage:std::uint8_t{engine,race,falloff,perks,beforeLocation,afterLocation,count};
struct Damage{
 std::array<float,static_cast<std::size_t>(Stage::count)> value;
 std::uint8_t order=0,reached=0; // order: bit i set when stage i was recorded after afterLocation
 constexpr Damage(){value.fill(std::numeric_limits<float>::quiet_NaN());}
 constexpr void record(Stage s,float v){
  const auto i=static_cast<std::size_t>(s);
  if(i>=value.size()||!std::isfinite(v))return;
  if(reached&(1u<<static_cast<unsigned>(Stage::afterLocation)))order|=static_cast<std::uint8_t>(1u<<i);
  value[i]=v;reached|=static_cast<std::uint8_t>(1u<<i);
 }
 constexpr bool has(Stage s)const{return reached>>static_cast<unsigned>(s)&1u;}
 constexpr float get(Stage s)const{return value[static_cast<std::size_t>(s)];}
 // true when Haze's race/perk stages ran after the location multiplier (CIF outermost).
 constexpr bool locationFirst()const{return order&(1u<<static_cast<unsigned>(Stage::perks));}
};

// ---- health read at Haze hit processing ------------------------------------
// Same formula as the existing perks (Runtime.h): current=max(0,HP),
// maximum=max(current,GetActorValueMax(Health)). Values at hook time, not after
// the engine wrote health.
struct Health{float current=0,maximum=0;
 constexpr float lost()const{return maximum>current?maximum-current:0.f;}
 constexpr float fraction()const{return maximum>0?current/maximum:0.f;}
};
constexpr Health health(float hp,float actorValueMax){
 const float current=std::isfinite(hp)?std::max(0.f,hp):0.f;
 const float maximum=std::isfinite(actorValueMax)?std::max(current,actorValueMax):current;
 return {current,maximum};
}

// ---- once per shot and target -------------------------------------------------
// Bounded foundation for future add-on effects: pellet damage stays per pellet;
// only an effect asks this table. Keyed by the gameplay shot key (shell sequence
// for shotguns, projectile for single bullets), never by debug identifiers.
// (G-11 F4) strict policy:
// - Fixed N rows; never grows. A row is live while 0 <= now-time <= window.
// - A live duplicate pair is refused. Expired/empty rows are reused first.
// - If every row is live (saturated), the NEW pair is refused too: an optional
//   add-on effect is skipped rather than risking a duplicate. Pellet damage never
//   asks this table, so it is never limited.
// - Caller duties: one owner thread or the caller's lock; one monotonic clock in
//   seconds for every call; clear() on game load/new game/session end. A clock
//   that went backwards (now < time) marks the row expired.
// the key is shot x target x effect kind (kind 0 = any/legacy), so
// two different add-on effects of one shell on one target are independent while
// each stays once. The window must be finite (G-12: +inf kept rows forever).
template<std::size_t N=128>struct ShotTargetOnce{
 struct Row{std::uint64_t shot=0;std::uint32_t target=0;std::uint8_t kind=0;double time=0;};
 std::array<Row,N> rows{};
 std::uint64_t refusedSaturated=0;
 static constexpr bool live(const Row& r,double now,double window){return r.shot&&now>=r.time&&now-r.time<=window;}
 constexpr bool claim(std::uint64_t shot,std::uint32_t target,double now,double window=5.0,std::uint8_t kind=0){
  if(!shot||!target||!std::isfinite(now)||!std::isfinite(window)||!(window>=0))return false;
  Row* free=nullptr;
  for(auto& r:rows){
   if(live(r,now,window)){if(r.shot==shot&&r.target==target&&r.kind==kind)return false;}
   else if(!free)free=&r;
  }
  if(!free){++refusedSaturated;return false;}
  *free={shot,target,kind,now};return true;
 }
 constexpr void clear(){rows={};refusedSaturated=0;}
};
}
