#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <array>

namespace hazeMerchant {
constexpr bool activeProgressModule(bool found,unsigned compileIndex){return found&&compileIndex<0xFF;}
struct LoadedReferenceBatch {
 std::array<std::uint32_t,128> ids{};
 unsigned size=0;
 bool queued=false;
 bool push(std::uint32_t id){
  if(!id||size==ids.size()||std::find(ids.begin(),ids.begin()+size,id)!=ids.begin()+size)return false;
  ids[size++]=id;const bool schedule=!queued;queued=true;return schedule;
 }
};
enum class RefreshReason : std::uint32_t { session=1, activation=2, dialogue=4, progress=8, barter=16, command=32 };
// Main-thread owner. Clock input is monotonic real time, independent of a
// paused menu's game delta. A request survives barter and bounded retry expiry;
// another explicit event may wake it, but never creates a second stock cycle.
struct RefreshGate {
 static constexpr unsigned retryLimit=8;
 std::uint64_t epoch=0;
 std::uint32_t reasons=0;
 unsigned attempts=0;
 bool active=false,pending=false,manualWake=false,hazeBarter=false,barterNotice=false;
 double next=0,safeAfter=0;
 void reset(std::uint64_t current,bool start=false){*this={};epoch=current;active=start;}
 bool request(std::uint64_t captured,RefreshReason reason,double now){
  if(!active||captured!=epoch||!std::isfinite(now))return false;
  if(!pending){attempts=0;next=now;}
  pending=manualWake=true;reasons|=static_cast<std::uint32_t>(reason);
  // Explicit events can wake an exhausted retry without bypassing the close
  // fence or a previous attempt's short minimum interval.
  if(attempts>=retryLimit)next=std::max(safeAfter,now);
  return true;
 }
 bool due(double now)const{return active&&pending&&(attempts<retryLimit||manualWake)&&std::isfinite(now)&&now>=next&&now>=safeAfter;}
 void barterOpened(std::uint64_t captured,bool isHaze,double now){
  if(!active||captured!=epoch)return;
  if(isHaze){hazeBarter=true;request(captured,RefreshReason::barter,now);}
 }
 void barterClosed(std::uint64_t captured,double now){
  if(!active||captured!=epoch||!std::isfinite(now))return;
  if(hazeBarter)request(captured,RefreshReason::barter,now);
  hazeBarter=false;barterNotice=false;
  safeAfter=now+.25;next=std::max(next,safeAfter);
 }
 void waitForBarter(double now){next=now+.25;}
 bool take(double now){
  if(!due(now))return false;
  manualWake=false;attempts=std::min(attempts+1,retryLimit);next=now+.25;return true;
 }
 void finish(bool complete,double now){
  if(complete){pending=manualWake=false;reasons=0;attempts=0;barterNotice=false;return;}
  static constexpr double backoff[]{.25,1,2,5,10,20,30,30};
  next=now+backoff[std::min(attempts?attempts-1:0,retryLimit-1)];
 }
};
}
