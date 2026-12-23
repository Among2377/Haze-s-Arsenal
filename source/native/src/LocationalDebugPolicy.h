#pragma once
#include "../../shared/HazeText.h"
#include "LocationalPolicy.h"
#include <array>
#include <span>
#include <optional>

namespace hazeLocation::debug {
enum class Armor : std::uint8_t { unknown, none, clothing, light, heavy };
constexpr std::uint32_t slotMask(std::span<const int> slots) noexcept {
 std::uint32_t mask=0;
 for(int slot:slots)if(slot>=30&&slot<=61)mask|=std::uint32_t{1}<<(slot-30);
 return mask;
}
constexpr Armor merge(Armor a,Armor b)noexcept{return a>b?a:b;}
constexpr Armor covered(std::uint32_t mask,const std::array<Armor,32>& slots)noexcept{
 if(!mask)return Armor::unknown;
 Armor result=Armor::none;
 for(unsigned i=0;i<32;++i)if(mask&(std::uint32_t{1}<<i))result=merge(result,slots[i]);
 return result;
}
constexpr std::string_view armorName(Armor a){
 constexpr std::array names{HZK("판정 불가"),HZK("방어구 없음"),HZK("의류"),HZK("경갑"),HZK("중갑")};
 return names[static_cast<unsigned>(a)];
}
constexpr std::string_view bodyName(Region r){
 constexpr std::array names{HZK("미분류"),HZK("머리"),HZK("목"),HZK("팔"),HZK("다리"),HZK("몸통")};
 return names[static_cast<unsigned>(r)];
}
constexpr std::string_view className(unsigned cls){
 constexpr std::array names{HZK("돌격소총"),HZK("기관단총"),HZK("권총"),"DMR",HZK("저격소총"),HZK("샷건")};
 return cls<names.size()?names[cls]:HZT("미분류");
}
struct Sample{unsigned cls=0;bool silver=false;Region region=Region::unknown;Armor armor=Armor::unknown;};
struct Shell {
 std::uint64_t id=0,seen=0;
 std::uint32_t victim=0;
 std::array<unsigned,6> counts{};
 double first=0,last=0,dirtySince=0;
 bool dirty=false;
};
// Caller-locked fixed storage (mailboxMutex). Presentation holds no game pointer or
// grows a per-hit queue. Native damage is independent of all these counters.
class Mailbox {
public:
 static constexpr std::size_t capacity=128;
 // Keep dedup longer than the normal 15s projectile cleanup, while avoiding
 // a growing registry at AA12's 200RPM. Overflow affects debug output only.
 static constexpr double emitInterval=.25,sampleInterval=.5,settle=.12,maxWait=.25,retention=20.,stale=2.;
 std::array<Shell,capacity> shells{};
 std::optional<Sample> ordinary;
 double nextEmit=0,nextSample=0,ordinaryAt=0;
 std::uint64_t overflow=0;
 bool pending=false;
 void reset()noexcept{shells={};ordinary.reset();nextEmit=nextSample=ordinaryAt=0;pending=false;}
 bool reserveSample(double now)noexcept{
  if(!std::isfinite(now)||now<nextSample)return false;
  nextSample=now+sampleInterval;return true;
 }
 void sample(Sample value,double now)noexcept{ordinary=value;ordinaryAt=now;pending=true;}
 bool count(std::uint64_t id,std::uint32_t victim,unsigned index,Region region,double now)noexcept{
  if(!id||!victim||index>=64||static_cast<unsigned>(region)>=6||!std::isfinite(now))return false;
  Shell* slot=nullptr;Shell* empty=nullptr;
  for(auto& s:shells){
   if(s.id&&now-s.last>retention)s={};
   if(s.id==id&&s.victim==victim){slot=&s;break;}
   if(!s.id&&!empty)empty=&s;
  }
  if(!slot){if(!empty){++overflow;return false;}slot=empty;*slot={};slot->id=id;slot->victim=victim;slot->first=now;}
  const auto bit=std::uint64_t{1}<<index;
  if(slot->seen&bit)return false;
  slot->seen|=bit;++slot->counts[static_cast<unsigned>(region)];slot->last=now;
  if(!slot->dirty)slot->dirtySince=now;
  slot->dirty=true;pending=true;return true;
 }
 // Return a VALUE copy only. A late valid pellet updates the cumulative summary
 // of its original shell/target; it never becomes a new shot or double count.
 std::optional<Shell> takeShell(double now)noexcept{
  if(now<nextEmit)return {};
  Shell* chosen=nullptr;
  for(auto& s:shells){
   if(s.dirty&&now-s.dirtySince>stale)s.dirty=false;
   if(s.dirty&&(now-s.last>=settle||now-s.dirtySince>=maxWait)&&(!chosen||s.dirtySince<chosen->dirtySince))chosen=&s;
  }
  if(!chosen)return {};
  auto out=*chosen;chosen->dirty=false;nextEmit=now+emitInterval;refreshPending();return out;
 }
 std::optional<Sample> takeSample(double now)noexcept{
  if(ordinary&&now-ordinaryAt>stale)ordinary.reset();
  if(now<nextEmit||!ordinary){refreshPending();return {};}
  auto out=ordinary;ordinary.reset();nextEmit=now+emitInterval;refreshPending();return out;
 }
 void refreshPending()noexcept{pending=ordinary.has_value();for(const auto& s:shells)pending|=s.dirty;}
};
}
