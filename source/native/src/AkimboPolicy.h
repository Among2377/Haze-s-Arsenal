#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string_view>
namespace hazeAkimbo {
inline constexpr unsigned local=0x1031, actionLocal=0x3700, abilityLocal=0x3701;
inline constexpr bool weapon(unsigned id){return id==local;}
enum class Hand:unsigned {right=0,left=1};
inline constexpr Hand other(Hand h){return h==Hand::right?Hand::left:Hand::right;}
inline constexpr unsigned action(Hand h,bool reload){return (reload?3u:1u)+static_cast<unsigned>(h);}
inline int available(int inventory,int otherLoaded){return std::max(0,inventory-std::max(0,otherLoaded));}
inline void clampReservations(int& right,int& left,int inventory){right=std::clamp(right,0,std::max(0,inventory));left=std::clamp(left,0,std::max(0,inventory-right));}
inline std::optional<Hand> nextReload(int right,int left,int capacity,int inventory,bool allowRight=true,int chamber=0){
 if(allowRight&&right<capacity&&available(inventory,left)>right)return Hand::right;
 if(left<capacity&&available(inventory,right)>left)return Hand::left;
 if(chamber>0)return nextReload(right,left,capacity+1,inventory,allowRight,0);   // step 4c
 return {};
}
// One bounded press per hand, consumed in input order. Holds never auto-fire.
struct Presses {
 std::array<double,2> age{-1,-1};std::array<std::uint64_t,2> order{};std::uint64_t serial=0;
 void clear(){age={-1,-1};order={};}
 void press(Hand hand){auto i=static_cast<unsigned>(hand);if(age[i]<0){age[i]=0;order[i]=++serial;}}
 void advance(double dt){if(!std::isfinite(dt)||dt<=0)return;for(auto& a:age)if(a>=0){a+=dt;if(a>.125)a=-1;}}
 std::optional<Hand> take(bool rightReady,bool leftReady){
  const bool r=age[0]>=0&&rightReady,l=age[1]>=0&&leftReady;
  if(!r&&!l)return {};const unsigned i=r&&(!l||order[0]<order[1])?0:1;age[i]=-1;return static_cast<Hand>(i);
 }
};
struct PreparationContext {
 std::uint64_t session=0,inputEpoch=0,equipRevision=0,generation=0;
 std::uint32_t weapon=0,instance=0;int view=-1;bool sneaking=false;
 bool operator==(const PreparationContext&)const=default;
};
struct Preparation {
 static constexpr double timeout=.35;
 PreparationContext owner;Hand hand=Hand::right;bool active=false,ready=false;double age=0;
 enum class Progress {waiting,acknowledged,invalid,expired};
 void clear(){*this={};}
 void begin(PreparationContext value,Hand selected){owner=value;hand=selected;active=true;ready=false;age=0;}
 bool ack(Hand selected,PreparationContext current){
  if(!active||ready||hand!=selected||owner!=current||current.view!=9)return false;
  ready=true;return true;
 }
 Progress advance(double dt,PreparationContext current,bool allowed){
  if(!active||owner!=current||!allowed||current.view!=9)return Progress::invalid;
  if(!std::isfinite(dt)||dt<0)return Progress::invalid;
  age+=dt;if(age>timeout)return Progress::expired;
  return ready?Progress::acknowledged:Progress::waiting;
 }
};

struct AbilityState {
 bool known=false,wanted=false;std::uintptr_t root=0;std::uint64_t session=0,equip=0;
 void clear(){*this={};}
 bool matches(bool desired,std::uintptr_t currentRoot,std::uint64_t currentSession,std::uint64_t currentEquip)const{
  return known&&wanted==desired&&root==currentRoot&&session==currentSession&&equip==currentEquip;
 }
 void observe(bool desired,std::uintptr_t currentRoot,std::uint64_t currentSession,std::uint64_t currentEquip){
  known=true;wanted=desired;root=currentRoot;session=currentSession;equip=currentEquip;
 }
};

// Only the new third-person pair uses these explicit cartridge-reload proofs.
// The engine reloadStop can precede authored annotation time; it is an exit
// notification and cannot prove that the selected hand finished its action.
enum class ReloadEvent {attach,doneRight,doneLeft,engineStop,doneFirstRight,doneFirstLeft};
inline std::optional<ReloadEvent> reloadEvent(std::string_view tag){
 if(tag=="arrowattach")return ReloadEvent::attach;
 if(tag=="hazeakimboreloaddoner")return ReloadEvent::doneRight;
 if(tag=="hazeakimboreloaddonel")return ReloadEvent::doneLeft;
 if(tag=="reloadstop")return ReloadEvent::engineStop;
 if(tag=="hazeakimboreloaddonefpr")return ReloadEvent::doneFirstRight;
 if(tag=="hazeakimboreloaddonefpl")return ReloadEvent::doneFirstLeft;
 return {};
}
struct ReloadContext {
 std::uint64_t session=0,generation=0,equipRevision=0;
 std::uint32_t weapon=0,instance=0;int view=-1;bool sneaking=false;
 bool operator==(const ReloadContext&)const=default;
};
struct ReloadProof {
 ReloadContext owner;Hand hand=Hand::right;
 bool active=false,attached=false,done=false;
 void clear(){*this={};}
 void begin(ReloadContext value,Hand selected,bool firstPerson=false){clear();owner=value;hand=selected;active=value.view==9||(firstPerson&&value.view==0);}
 // The Native event consumer uses this same pure gate. Each proof is latched
 // independently to tolerate main-thread task delivery order. Neither one
 // alone grants ammunition; Magazine.complete still owns the minimum time.
 bool record(ReloadEvent event,ReloadContext current,bool holderPlayer,bool startPending,bool valid){
  if(!active||!holderPlayer||startPending||!valid||owner!=current)return false;
  if(event==ReloadEvent::engineStop)return false;
  if(event==ReloadEvent::attach){if(attached)return false;attached=true;return true;}
  const bool first=event==ReloadEvent::doneFirstRight||event==ReloadEvent::doneFirstLeft;
  if(current.view!=(first?0:9))return false;
  const auto selected=event==ReloadEvent::doneRight||event==ReloadEvent::doneFirstRight?Hand::right:Hand::left;
  if(selected!=hand||done)return false;
  done=true;return true;
 }
};

}
