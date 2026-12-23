#pragma once
#include "LocationalData.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <istream>
#include <limits>
#include <string>

namespace hazeLocation {
enum class Region : unsigned { unknown, head, neck, arms, legs, torso };
enum class Helmet { none, light, heavy };
enum class State { off, conflict, unavailable, waiting, mappingMissing, active };
constexpr State effective(bool preference,bool ald,bool api,bool session,bool mappings){
 if(!preference)return State::off;
 if(ald)return State::conflict;
 if(!api)return State::unavailable;
 if(!session)return State::waiting;
 return mappings?State::active:State::mappingMissing;
}
// Startup postponed until the game thread is confirmed: report waiting, not an API failure.
constexpr State effective(bool preference,bool ald,bool api,bool session,bool mappings,bool pending){
 const auto s=effective(preference,ald,api,session,mappings);
 return pending&&s==State::unavailable?State::waiting:s;
}
// Game-task thread ID is learned from an SKSE task. Zero means not yet
// observed, which keeps the location path off (original Haze damage only).
constexpr bool sameThread(std::uint32_t recorded,std::uint32_t current){return recorded!=0&&recorded==current;}
template<std::size_t N>constexpr bool contains(std::string_view node,const std::array<std::string_view,N>& tokens){
 for(auto token:tokens)if(node.find(token)!=node.npos)return true;
 return false;
}
// Preserve the documented case-sensitive node patterns and first-match order.
// No regex construction/execution, allocations or fuzzy limb guesses per hit.
constexpr Region classify(std::string_view node){
 if(contains(node,headTokens))return Region::head;
 if(contains(node,neckTokens))return Region::neck;
 if(contains(node,armsTokens))return Region::arms;
 if(contains(node,legsTokens))return Region::legs;
 if(contains(node,torsoTokens))return Region::torso;
 return Region::unknown;
}
constexpr std::string_view regionName(Region r){
 constexpr std::array names{"unknown","head","neck","arms","legs","torso"};
 return names[static_cast<unsigned>(r)];
}
constexpr float multiplier(unsigned weaponClass,bool silver,Region region,Helmet helmet,bool neckExcluded,bool cqc){
 if(weaponClass>=6)return 1.f;
 const auto& r=rates[weaponClass*2+(silver?1:0)];
 float value=r.unknown;
 switch(region){
 case Region::head:value=helmet==Helmet::heavy?r.heavy:helmet==Helmet::light?r.light:r.head;break;
 case Region::neck:value=neckExcluded?r.excludedNeck:r.neck;break;
 case Region::arms:value=r.arms;break;
 case Region::legs:value=r.legs;break;
 case Region::torso:value=r.torso;break;
 default:break;
 }
 if(weaponClass==2&&cqc&&(region==Region::head||(region==Region::neck&&!neckExcluded)))value+=cqcBonus;
 return value;
}
inline bool scale(float& damage,float factor){
 if(!std::isfinite(damage)||damage<0||!std::isfinite(factor)||factor<0)return false;
 const double result=double(damage)*factor;
 if(result>std::numeric_limits<float>::max())return false;
 damage=static_cast<float>(result);return true;
}
struct Settings {bool enabled=true,diagnostics=false,hitMessages=false;};
inline void readSettings(std::istream& in,Settings& s){
 std::string line;bool section=false;
 auto trim=[](std::string_view v){auto a=v.find_first_not_of(" \t\r\n");if(a==v.npos)return std::string_view{};return v.substr(a,v.find_last_not_of(" \t\r\n")-a+1);};
 while(std::getline(in,line)){
  std::string_view t=line;if(t.starts_with("\xEF\xBB\xBF"))t.remove_prefix(3);
  t=trim(t.substr(0,t.find_first_of(";#")));if(t.empty())continue;
  if(t.front()=='['){section=t=="[LocationalDamage]";continue;}if(!section)continue;
  const auto eq=t.find('=');if(eq==t.npos)continue;
  auto key=trim(t.substr(0,eq)),value=trim(t.substr(eq+1));if(value!="0"&&value!="1")continue;
  if(key=="bEnabled")s.enabled=value=="1";
  if(key=="bDiagnostics")s.diagnostics=value=="1";
  if(key=="bHitMessages")s.hitMessages=value=="1";
 }
}
// Stack-bound identities only: no raw game pointer is retained after the call.
// Nested calls for another pellet remain independent; the same HitData cannot
// receive our multiplier twice while the original hit handler is on the stack.
struct HitScope {
 inline static thread_local HitScope* current=nullptr;
 const void* identity;HitScope* parent;bool first=true;
 explicit HitScope(const void* hit):identity(hit),parent(current){
  for(auto p=parent;p;p=p->parent)if(p->identity==hit){first=false;break;}
  current=this;
 }
 ~HitScope(){current=parent;}
 HitScope(const HitScope&)=delete;
 HitScope& operator=(const HitScope&)=delete;
};
}
