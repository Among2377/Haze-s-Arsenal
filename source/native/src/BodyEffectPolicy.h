#pragma once
#include "HitConditionPolicy.h"
#include "CastInterruptPolicy.h"
#include <array>
#include <cmath>
#include <cstdint>

// pure decision policy for optional body-hit add-on effects that
// marksmanship PERKS may request later (no standalone
// body-part effects; only perk-driven ones). No game types. Nothing is active
// until a perk provider is registered and returns a request; this file only
// decides "may this hit start effect K on this target now". Normal pellet damage,
// XP and the approved multipliers never pass through here.
// Rules:
// - Unknown never satisfies a requirement (unconfirmed CIF location, unknown wear,
//   critical/sneak not recorded, unknown block).
// - One attempt per shot x target x effect kind (ShotTargetOnce): an 8-pellet
//   shell rolls the chance ONCE per target, on the first pellet that passes the
//   filters. A per-target x kind cooldown is separate. Both tables are fixed-size
//   and refuse new add-ons when full (damage/XP are never limited).
namespace hazeEffects {
using hazeHit::Tri;
// Executors in BodyEffects.h: timed spell (slow/weaken/bleed), cast interrupt,
// stamina/magicka damage, knockdown (ragdoll, independent of any poise mod).
enum class Kind:std::uint8_t{none,slow,weaken,castInterrupt,bleed,stamina,magicka,knockdown,count};
// Body part groups derived from a CONFIRMED CIF result.
enum class Part:std::uint8_t{head,neck,torso,arms,legs,equipment,creature,count};
constexpr std::uint16_t bit(Part p){return p<Part::count?std::uint16_t(1u<<static_cast<unsigned>(p)):0;}
enum class Stack:std::uint8_t{refresh,strongest,add};
// Requirements: all set bits must be met with a KNOWN value.
enum Require:std::uint16_t{critical=1,sneak=2,partUnarmored=4,partLightOrNone=8,notBlocked=16};
// Exclusions computed by the runtime from the live target (true = immune).
enum Immune:std::uint16_t{dead=1,dragon=2,large=4,essential=8,undead=16,dwarven=32,staggered=64,player=128,ragdoll=256};
inline constexpr std::uint16_t knownParts=(1u<<static_cast<unsigned>(Part::count))-1u;
inline constexpr std::uint8_t knownClasses=(1u<<6)-1u;
inline constexpr std::uint16_t knownRequirements=critical|sneak|partUnarmored|partLightOrNone|notBlocked;
inline constexpr std::uint16_t knownImmunities=dead|dragon|large|essential|undead|dwarven|staggered|player|ragdoll;
constexpr bool validKind(Kind kind){return kind>Kind::none&&kind<Kind::count;}
constexpr bool timed(Kind kind){return kind==Kind::slow||kind==Kind::weaken||kind==Kind::bleed;}
// One request = one effect a perk wants to try on this hit.
struct Spec{
 bool enabled=false;
 Kind kind=Kind::none;
 std::uint16_t parts=0;std::uint8_t classes=0;          // 0 = any part (even unknown) / any class; else bit(Part), bit per class 0..5
 float chance=0,magnitude=0,duration=0,cooldown=0;      // chance 0..1, seconds
 Stack stack=Stack::refresh;std::uint8_t maxStacks=1;
 std::uint16_t need=0,immune=0;                         // Require bits, Immune bits
 std::uint32_t spell=0;                                 // spell FormID for timed-spell kinds (resolved by the perk layer)
 hazeCastInterrupt::PerkIntent castIntent;              // populated only by an already-approved cast-interrupt perk
 bool valid()const{
  if(!validKind(kind)||stack>Stack::add||(parts&~knownParts)||(classes&~knownClasses)||
     (need&~knownRequirements)||(immune&~knownImmunities)||
     !std::isfinite(chance)||chance<0||chance>1||!std::isfinite(magnitude)||magnitude<0||
     !std::isfinite(duration)||duration<0||duration>600||!std::isfinite(cooldown)||cooldown<0||cooldown>3600||!maxStacks)return false;
  // These are the existing executors' prerequisites, not new perk values.
  // Knockdown magnitude 0 keeps the existing engine-default-strength path;
  // cast interrupt requires no spell/magnitude/duration.
  if(timed(kind))return spell&&duration>0&&magnitude>0;
  if(kind==Kind::stamina||kind==Kind::magicka)return magnitude>0;
  return true;
 }
};
struct Conditions{
 bool partKnown=false;Part part=Part::torso;            // false: CIF location not confirmed for this call
 unsigned cls=6;                                        // 0..5 ammo class, 6 = unknown/non-firearm
 Tri critical=Tri::unknown,sneak=Tri::unknown;
 hazeHit::ArmorClass wear=hazeHit::ArmorClass::unknown;
 hazeHit::Block block=hazeHit::Block::none;bool blockKnown=false;
 std::uint16_t immune=0;                                // Immune bits that apply to the target
 bool valid()const{
  return part<Part::count&&cls<=6&&critical<=Tri::yes&&sneak<=Tri::yes&&
   wear<=hazeHit::ArmorClass::mixed&&block<=hazeHit::Block::weapon&&!(immune&~knownImmunities);
 }
};
enum class Reason:std::uint8_t{fire,off,invalidSpec,partUnknown,part,cls,requirement,immune,cooldown,duplicate,chance,invalidConditions};
// Filters only (no chance, no tables).
inline Reason filter(const Spec& s,const Conditions& c){
 if(!s.enabled)return Reason::off;
 if(!s.valid())return Reason::invalidSpec;
 if(!c.valid())return Reason::invalidConditions;
 if(s.parts){
  if(!c.partKnown)return Reason::partUnknown;
  if(!(s.parts&bit(c.part)))return Reason::part;
 }
 if(s.classes&&(c.cls>5||!(s.classes>>c.cls&1u)))return Reason::cls;
 if(s.immune&c.immune)return Reason::immune;
 if((s.need&critical)&&c.critical!=Tri::yes)return Reason::requirement;
 if((s.need&sneak)&&c.sneak!=Tri::yes)return Reason::requirement;
 if((s.need&partUnarmored)&&c.wear!=hazeHit::ArmorClass::none)return Reason::requirement;
 if((s.need&partLightOrNone)&&c.wear!=hazeHit::ArmorClass::none&&c.wear!=hazeHit::ArmorClass::light&&c.wear!=hazeHit::ArmorClass::cloth)return Reason::requirement;
 if((s.need&notBlocked)&&(!c.blockKnown||c.block!=hazeHit::Block::none))return Reason::requirement;
 return Reason::fire;
}
inline Reason decide(const Spec& s,const Conditions& c,float roll){
 const auto r=filter(s,c);if(r!=Reason::fire)return r;
 if(!(std::isfinite(roll)&&roll>=0&&roll<1)||roll>=s.chance)return Reason::chance;
 return Reason::fire;
}
// Per target x kind cooldown, fixed N rows; full -> refuse (the add-on is skipped).
template<std::size_t N=128>struct Cooldowns{
 struct Row{std::uint32_t target=0;Kind kind=Kind::none;double until=0;};
 std::array<Row,N> rows{};std::uint64_t refusedSaturated=0;
 bool ready(std::uint32_t target,Kind kind,double now)const{
  if(!target||!validKind(kind)||!std::isfinite(now)||now<0)return false;
  for(const auto& r:rows)if(r.target==target&&r.kind==kind&&now>=0&&now<r.until)return false;
  return true;
 }
 // Starts a cooldown; false when one is running, inputs are invalid or the table is full.
 bool start(std::uint32_t target,Kind kind,double now,double seconds){
  if(!target||!validKind(kind)||!std::isfinite(now)||now<0||!std::isfinite(seconds)||seconds<0||!std::isfinite(now+seconds))return false;
  if(!ready(target,kind,now))return false;
  if(seconds==0)return true;
  Row* free=nullptr;
  for(auto& r:rows)if(!(now<r.until)&&!free)free=&r;  // empty or expired; caller clears on load/new game
  if(!free){++refusedSaturated;return false;}
  *free={target,kind,now+seconds};return true;
 }
 void clear(){rows={};refusedSaturated=0;}
};
// Whole admission of one request for one pellet/bullet hit:
// filters -> cooldown ready -> once per shot x target x kind -> ONE chance roll -> cooldown.
// The roll is taken from `roll()` only after the once claim, so later pellets of
// the same shell never re-roll.
template<class Roll,std::size_t A,std::size_t B>
Reason admit(const Spec& s,const Conditions& c,std::uint64_t shot,std::uint32_t target,double now,
             hazeHit::ShotTargetOnce<A>& once,Cooldowns<B>& cooldowns,Roll&& roll){
 const auto r=filter(s,c);if(r!=Reason::fire)return r;
 if(!cooldowns.ready(target,s.kind,now))return Reason::cooldown;
 if(!once.claim(shot,target,now,5.0,static_cast<std::uint8_t>(s.kind)))return Reason::duplicate;
 const float value=roll();
 if(!(std::isfinite(value)&&value>=0&&value<1)||value>=s.chance)return Reason::chance;
 if(!cooldowns.start(target,s.kind,now,s.cooldown))return Reason::cooldown;
 return Reason::fire;
}
// Bounded request list a perk provider fills for one hit.
template<std::size_t N=8>struct Requests{
 std::array<Spec,N> items{};std::size_t size=0;
 // Provider storage is public. Consumers must not trust a malformed size.
 constexpr std::size_t boundedSize()const{return size<N?size:N;}
 bool add(const Spec& s){if(size>=N)return false;items[size++]=s;return true;}
};
// This provider helper consumes a decision already made by the existing Witch
// Hunter perk. No extra part restriction, chance roll or ten-second timer.
inline bool witchHunterRequest(const hazeCastInterrupt::PerkIntent& intent,unsigned cls,
                              std::uint32_t weapon,Requests<>& requests){
 if(cls!=5||!intent.valid()||!weapon||weapon!=intent.weapon)return false;
 Spec request;request.enabled=true;request.kind=Kind::castInterrupt;
 request.classes=1u<<5;request.chance=1.f;request.cooldown=0.f;request.castIntent=intent;
 return requests.add(request);
}
// Stacking of one effect kind on one target: returns the magnitude to apply.
inline float stacked(Stack mode,float current,float incoming,unsigned stacks,unsigned maxStacks){
 const float retained=std::isfinite(current)&&current>=0?current:0.f;
 if(mode>Stack::add||!std::isfinite(incoming)||incoming<0||!maxStacks)return retained;
 switch(mode){
  case Stack::refresh:return incoming;
  case Stack::strongest:return retained>incoming?retained:incoming;
  case Stack::add:{
   if(stacks>=maxStacks)return retained;
   const float next=retained+incoming;
   // Refuse only the overflowing addition; never invent a balance cap.
   return std::isfinite(next)?next:retained;
  }
 }
 return retained;
}
// Vanilla stagger scaling for a future "more stagger" perk when no poise mod owns
// stagger. Finite, non-negative, capped; NaN/negative inputs keep the engine value.
inline float scaledStagger(float engine,float multiplier,float add=0,float cap=4.f){
 if(!std::isfinite(engine)||engine<0)return engine;
 if(!std::isfinite(multiplier)||multiplier<0)multiplier=1;
 if(!std::isfinite(add)||add<0)add=0;
 const float v=engine*multiplier+add;
 return v>cap?(engine>cap?engine:cap):v;               // never lower a value already above the cap
}
}
