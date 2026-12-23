#pragma once
#include <array>
#include <cstdint>

// Value-only identity of the ordinary hand spells observed by an existing perk.
// This is not a new proc rule, a global cast ID, or a claim that a same-spell
// restart without an observed state change can be distinguished by the engine.
namespace hazeCastInterrupt {
inline constexpr unsigned charging=5,casting=6;
constexpr bool activeState(unsigned state){return state==charging||state==casting;}
struct Hand {
 std::uint32_t spell=0;unsigned state=0;bool ordinary=false;
 constexpr bool active()const{return spell&&activeState(state);}
};
struct Receipt {
 std::array<Hand,2> hands{};
 constexpr bool valid()const{
  bool any=false;
  for(const auto& hand:hands){
   if(hand.active()){if(!hand.ordinary)return false;any=true;}
  }
  return any;
 }
};
// Both hands must still match. Do not interrupt a new spell, a new hand, a
// newly-started staff/scroll, or a casting -> charging restart. Natural forward
// progress from charging to casting is permitted. No actor state is written.
constexpr bool matches(const Receipt& captured,const Receipt& current){
 if(!captured.valid()||!current.valid())return false;
 for(unsigned i=0;i<captured.hands.size();++i){
  const auto& before=captured.hands[i];const auto& after=current.hands[i];
  if(before.spell!=after.spell||before.ordinary!=after.ordinary)return false;
  if(before.active()!=after.active())return false;
  if(!before.active()){if(before.state!=after.state)return false;continue;}
  if(!after.ordinary||(before.state==casting&&after.state==charging))return false;
 }
 return true;
}
// Existing Witch Hunter eligibility is decided before the engine applies the
// hit. The synchronous hit snapshot carries only this immutable intent to the
// C04 provider; the provider must not roll or claim its ten-second cooldown again.
struct PerkIntent {
 Receipt cast;
 std::uint32_t weapon=0,owner=0,session=0,epoch=0;
 unsigned perk=0;
 constexpr bool valid()const{return perk==186&&weapon&&cast.valid();}
};
constexpr bool sameOwner(const PerkIntent& intent,bool enabled,unsigned perkRank,
 std::uint32_t session,std::uint32_t epoch,std::uint32_t weapon,std::uint32_t owner){
 return intent.valid()&&enabled&&perkRank&&intent.session==session&&intent.epoch==epoch&&
  intent.weapon==weapon&&intent.owner==owner;
}
}
