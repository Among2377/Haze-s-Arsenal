#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <istream>
#include <string>
#include <string_view>

// Haze's Supplies: pure state machine. No game types, so every transition is
// unit-tested. One live slot per kind (5 milestones + 1 regular); a slot holds
// a unique event ID until the player actually claims ammunition from it.
namespace hazeSupply {
inline constexpr unsigned milestones=5,kinds=6,regularKind=5,ammoChoices=6;
constexpr unsigned pageChoice(unsigned page,unsigned button){return page<2&&button<3?page*3+button:ammoChoices;}
inline constexpr unsigned letter(unsigned kind){return 0x2A00+kind;} // Haze_Arsenal.esp BOOK
// Level 20 has a second text for a Dragonborn player (MQ104 stage 160 done).
// It is the same event: one slot, one claim, one timer reset.
inline constexpr unsigned dragonbornLetter=0x2A06;
inline constexpr int threshold(unsigned kind){return static_cast<int>(kind+1)*20;}
enum Stage:std::uint8_t{empty=0,pending=1,dispatched=2,delivered=3};
enum Variant:std::uint8_t{unset=0,common=1,dragonborn=2}; // level-20 letter text only
// pad[0] is a persisted failed-transaction lock; pad[1] stays reserved. Layout
// remains compatible with v1 saves, whose padding was initialized to zero.
struct Slot{std::uint32_t id=0;std::uint8_t stage=empty,variant=unset,pad[2]{};float createdDay=0;};
struct State{
 std::uint32_t initialized=0;   // 1 once the feature has seen this save with the skill module active
 std::uint32_t migrated=0;      // 1 when initialized on an existing save (no retroactive letters)
 std::uint32_t nextId=1;
 std::uint32_t generated=0;     // milestone bitmask: event created (or retired by migration)
 std::uint32_t claimed=0;       // milestone bitmask: ammunition received (or retired by migration)
 std::uint32_t regularStarted=0;
 float lastClaimDay=0;          // GameDaysPassed of the last actual claim
 std::uint32_t claims=0;        // lifetime successful claims, diagnostics only
 std::uint32_t regularBaseline=0; // regular letters the player held when the current one was sent
 std::array<Slot,kinds> slots{};
};
static_assert(sizeof(Slot)==12&&sizeof(State)==36+12*kinds);

constexpr int intervalDays(int value){return value<1?1:value>30?30:value;}
// Highest bracket only: 80 -> 175, never 100+125+150+175.
constexpr int rounds(int level){return level>=100?200:level>=80?175:level>=60?150:level>=40?125:100;}
constexpr int wholeLevel(float level){return std::isfinite(level)&&level>0?static_cast<int>(level+1e-4f):0;}

inline bool valid(const State& s){
 if(s.initialized!=1||s.migrated>1||s.regularStarted>1||s.nextId==0||(s.generated>>milestones)||(s.claimed>>milestones)||
    (s.claimed&~s.generated)||!std::isfinite(s.lastClaimDay)||s.lastClaimDay<0)return false;
 for(unsigned k=0;k<kinds;++k){
  const auto& slot=s.slots[k];
  if(slot.stage>delivered||slot.variant>dragonborn||slot.pad[0]>1||slot.pad[1]||(slot.stage==empty&&slot.pad[0])||(k!=0&&slot.variant!=unset)||(slot.stage==empty)!=(slot.id==0)||(slot.id&&slot.id>=s.nextId)||!std::isfinite(slot.createdDay))return false;
  if(k<milestones&&slot.stage!=empty&&(!(s.generated>>k&1)||(s.claimed>>k&1)))return false;
 }
 return true;
}
// New game: everything is earned from now on.
inline void start(State& s){s={};s.initialized=1;}
// Existing save first seen with the skill module: retire passed milestones
// without letters and start the regular cycle today (no backfill).
inline void migrate(State& s,int level,float today){
 start(s);s.migrated=1;
 for(unsigned k=0;k<milestones;++k)if(level>=threshold(k)){s.generated|=1u<<k;s.claimed|=1u<<k;}
 if(level>=threshold(0)){s.regularStarted=1;s.lastClaimDay=today;}
}
inline float dueDay(const State& s,int interval){return s.lastClaimDay+static_cast<float>(intervalDays(interval));}
// Creates each due event once. Re-evaluating any number of times is idempotent:
// milestones are gated by `generated`, the regular event by its occupied slot.
inline unsigned evaluate(State& s,int level,float today,int interval){
 if(s.initialized!=1||!std::isfinite(today))return 0;
 unsigned created=0;
 for(unsigned k=0;k<milestones;++k)if(level>=threshold(k)&&!(s.generated>>k&1)){
  s.generated|=1u<<k;s.slots[k]={s.nextId++,pending,unset,{},today};created|=1u<<k;
 }
 auto& regular=s.slots[regularKind];
 if(s.regularStarted&&level>=threshold(0)&&regular.stage==empty&&today>=dueDay(s,interval)){
  regular={s.nextId++,pending,unset,{},today};created|=1u<<regularKind;
 }
 return created;
}
inline constexpr Variant variantFor(bool stage160Done){return stage160Done?dragonborn:common;}
// `sent` records which level-20 text went to the courier; the final text is
// decided again when the courier hands it over (markDelivered).
inline bool markDispatched(State& s,unsigned kind,std::uint32_t id,std::uint32_t heldLetters=0,Variant sent=unset){
 if(kind>=kinds||!id||s.slots[kind].id!=id||s.slots[kind].stage!=pending)return false;
 s.slots[kind].stage=dispatched;if(kind==regularKind)s.regularBaseline=heldLetters;
 if(kind==0)s.slots[kind].variant=sent;return true;
}
// Inventory counts do not prove delivery: taking an old regular letter from a
// chest can increase them too. Only the bound courier container is trusted.
constexpr bool deliverySourceValid(std::uint32_t from,std::uint32_t courierContainer){return courierContainer&&from==courierContainer;}
constexpr bool offerResponseValid(std::uint64_t epoch,std::uint64_t token,std::uint64_t currentEpoch,std::uint64_t currentToken){return token&&epoch==currentEpoch&&token==currentToken;}
// Resend recovery: only an event the courier has not delivered may be queued again.
inline bool resendable(const State& s,unsigned kind){return kind<kinds&&!s.slots[kind].pad[0]&&s.slots[kind].stage==dispatched;}
inline bool requeue(State& s,unsigned kind){if(!resendable(s,kind))return false;s.slots[kind].stage=pending;return true;}
// Hand-over is final: the delivered level-20 text never changes afterwards,
// whatever happens to MQ104 later.
inline bool markDelivered(State& s,unsigned kind,Variant finalText=unset){
 if(kind>=kinds||s.slots[kind].stage!=dispatched)return false;
 s.slots[kind].stage=delivered;if(kind==0&&finalText!=unset)s.slots[kind].variant=finalText;return true;
}
// Milestone letters are unique per save, so the letter itself proves the event.
// Old regular letters share one base form; only a newly delivered one opens it.
inline bool claimable(const State& s,unsigned kind){
 if(kind>=kinds||s.slots[kind].pad[0])return false;const auto stage=s.slots[kind].stage;
 return kind==regularKind?stage==delivered:stage==dispatched||stage==delivered;
}
inline bool blockClaim(State& s,unsigned kind,std::uint32_t id){
 if(kind>=kinds||!id||s.slots[kind].id!=id)return false;s.slots[kind].pad[0]=1;return true;
}
// Commits only the exact event that was offered; a stale or repeated choice is ignored.
inline bool claim(State& s,unsigned kind,std::uint32_t id,float today){
 if(!claimable(s,kind)||s.slots[kind].id!=id||!std::isfinite(today))return false;
 s.slots[kind]={};if(kind<milestones)s.claimed|=1u<<kind;
 s.regularStarted=1;s.lastClaimDay=today;++s.claims;return true;
}
inline unsigned kindOfLetter(unsigned formID){const auto local=formID&0xFFFFFF;if(local==dragonbornLetter)return 0;return local>=letter(0)&&local<letter(kinds)?local-letter(0):kinds;}

// MCM Helper INI: [Marksmanship] iSupplyDays. Later files override earlier ones.
inline void readInterval(std::istream& in,int& days){
 std::string line;bool section=false;
 auto trim=[](std::string_view v){auto a=v.find_first_not_of(" \t\r\n");if(a==v.npos)return std::string_view{};return v.substr(a,v.find_last_not_of(" \t\r\n")-a+1);};
 while(std::getline(in,line)){
  std::string_view t=line;if(t.starts_with("\xEF\xBB\xBF"))t.remove_prefix(3);
  t=trim(t.substr(0,t.find_first_of(";#")));if(t.empty())continue;
  if(t.front()=='['){section=t=="[Marksmanship]";continue;}if(!section)continue;
  const auto eq=t.find('=');if(eq==t.npos||trim(t.substr(0,eq))!="iSupplyDays")continue;
  const auto value=trim(t.substr(eq+1));int parsed=0;bool digits=!value.empty()&&value.size()<=3;
  for(char c:value){if(c<'0'||c>'9'){digits=false;break;}parsed=parsed*10+(c-'0');}
  if(digits)days=intervalDays(parsed);
 }
}
}
