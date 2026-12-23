#pragma once
#include <array>
#include <cstdint>
#include <limits>
#include <cstring>
#include <optional>
namespace hazeStory {
// Version 1 co-saves contain the first six words. Keep their order stable.
struct LegacyState {std::uint32_t initialized=0,spawn=0,intro=0,silver=0,stage=0,migrated=0;};
struct State {std::uint32_t initialized=0,spawn=0,intro=0,silver=0,stage=0,migrated=0,giftClaimed=0;};
inline constexpr unsigned startLevel=2;
inline void evaluate(State& s,unsigned level,float /*archery*/,bool inside,unsigned silverLevel,bool customSkill=false,float marksmanship=0) {
 s.initialized=1;
 if(customSkill)s.silver=marksmanship>=30?1:0;
 else if(silverLevel&&level>=silverLevel)s.silver=1;
 if(s.intro){s.spawn=1;return;}
 // Introduction is available at character level 2 in both progression modes.
 if(!s.spawn&&level>=startLevel){s.spawn=1;s.stage=10;}
 if(s.spawn&&s.stage==10&&inside)s.stage=20;
}
inline void migrate(State& s,bool silver){s={1,1,1,silver?1u:0u,100,1,1};}
inline State upgrade(const LegacyState& old){
 return {old.initialized,old.spawn,old.intro,old.silver,old.stage,old.migrated,(old.intro||old.migrated)?1u:0u};
}
inline bool valid(const State& s){return s.initialized==1&&s.spawn<=1&&s.intro<=1&&s.silver<=1&&s.migrated<=1&&s.giftClaimed<=1&&(s.stage==0||s.stage==10||s.stage==20||s.stage==100);}
inline bool giftEligible(const State& s){return s.initialized==1&&s.spawn==1&&s.stage==20&&!s.intro&&!s.migrated&&!s.giftClaimed;}
inline bool reserveGift(State& s,bool formsReady){if(!formsReady||!giftEligible(s))return false;s.giftClaimed=1;return true;}
inline bool inventoryRoom(std::int32_t weapons,std::int32_t ammo,std::int32_t rounds){return weapons>=0&&ammo>=0&&rounds>0&&weapons<std::numeric_limits<std::int32_t>::max()&&ammo<=std::numeric_limits<std::int32_t>::max()-rounds;}
inline bool giftCommitted(std::int32_t beforeWeapon,std::int32_t afterWeapon,std::int32_t beforeAmmo,std::int32_t afterAmmo,std::int32_t rounds){
 return static_cast<std::int64_t>(afterWeapon)-beforeWeapon==1&&static_cast<std::int64_t>(afterAmmo)-beforeAmmo==rounds;
}
inline bool complete(State& s){if(!s.spawn||s.stage!=20||s.intro)return false;s.intro=1;s.stage=100;return true;}

// v3 records even an explicitly unstarted Story. A gun record is not evidence
// that the introduction was completed, or that the character predates Story.
struct SavedStateV3 {State story;std::uint32_t presence=1;};
static_assert(sizeof(State)==28&&sizeof(SavedStateV3)==32);
inline bool empty(const State& s){return !s.initialized&&!s.spawn&&!s.intro&&!s.silver&&!s.stage&&!s.migrated&&!s.giftClaimed;}
inline std::optional<State> decode(unsigned version,const void* bytes,unsigned size){
 if(!bytes)return std::nullopt;
 State result{};
 if(version==1&&size==sizeof(LegacyState)){
  LegacyState old{};std::memcpy(&old,bytes,size);result=upgrade(old);
 }else if(version==2&&size==sizeof(State))std::memcpy(&result,bytes,size);
 else if(version==3&&size==sizeof(SavedStateV3)){
  SavedStateV3 saved{};std::memcpy(&saved,bytes,size);
  if(saved.presence!=1)return std::nullopt;
  result=saved.story;
  if(empty(result))return result;
 }else return std::nullopt;
 return valid(result)?std::optional<State>{result}:std::nullopt;
}
struct EngineProgress {bool completed=false,introDone=false,spawned=false,silver=false;unsigned stage=0;};
enum class Recovery {stored,unstarted,engineCompleted,engineInProgress};
struct Recovered {State story;Recovery reason;};
inline Recovered recover(const State& stored,bool loaded,const EngineProgress& e){
 if(loaded&&valid(stored))return {stored,Recovery::stored};
 if(e.completed||e.introDone||e.stage>=100)
  return {{1,1,1,e.silver?1u:0u,100,0,1},Recovery::engineCompleted};
 if(e.spawned||e.stage>=10){
  // With a missing receipt an active quest cannot prove whether its gift was
  // already delivered. Resume the quest, conservatively suppress another gift.
  return {{1,1,0,e.silver?1u:0u,e.stage>=20?20u:10u,0,1},Recovery::engineInProgress};
 }
 return {{1,0,0,e.silver?1u:0u,0,0,0},Recovery::unstarted};
}
}
