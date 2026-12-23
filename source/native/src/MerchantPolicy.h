#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <algorithm>
#include <vector>
#include "MerchantCatalog.h"
namespace hazeMerchant {
// at most dailyGunsPerTier guns of each tier per restock cycle, a uniform random subset of
// that tier's offered guns (all of them when the pool fits). tiers[i] = 1..3 offered, 0 = not offered. Each tier has its
// own stream, so unlocking one tier keeps the other tiers' picks. Deterministic for one seed (the saved cycle day).
inline constexpr unsigned dailyGunsPerTier=20;
inline constexpr std::uint64_t mix64(std::uint64_t x){
 x+=0x9E3779B97F4A7C15ull;x=(x^(x>>30))*0xBF58476D1CE4E5B9ull;x=(x^(x>>27))*0x94D049BB133111EBull;return x^(x>>31);
}
inline std::uint64_t daySeed(float day){std::uint32_t bits=0;std::memcpy(&bits,&day,sizeof bits);return mix64(bits);}
inline std::vector<bool> dailyGunPicks(const std::vector<unsigned>& tiers,std::uint64_t seed,unsigned perTier=dailyGunsPerTier){
 std::vector<bool> out(tiers.size(),false);
 for(unsigned t=1;t<=3;++t){
  std::vector<std::size_t> pool;for(std::size_t i=0;i<tiers.size();++i)if(tiers[i]==t)pool.push_back(i);
  std::uint64_t s=mix64(seed^(0x51ED270B27ull*t));
  const std::size_t n=std::min<std::size_t>(perTier,pool.size());
  for(std::size_t k=0;k<n;++k){s=mix64(s);const auto j=k+static_cast<std::size_t>(s%(pool.size()-k));std::swap(pool[k],pool[j]);out[pool[k]]=true;}
 }
 return out;
}
// v1/v2 SKSE saves use this exact 24-byte layout.
struct LegacyState {std::uint32_t initialized=0,gunMask=0,silverUnlocked=0;float normalDay=0,silverDay=0,goldGunDay=0;};
static_assert(sizeof(LegacyState)==24);
struct State {std::uint32_t initialized=0;std::uint64_t gunMask=0;std::uint32_t silverUnlocked=0;float normalDay=0,silverDay=0,goldGunDay=0;};
static_assert(sizeof(State)==32); // v3/v4 SKSE record: keep every offset unchanged.
inline State migrate(const LegacyState& s){return {s.initialized,s.gunMask,s.silverUnlocked,s.normalDay,s.silverDay,s.goldGunDay};}
inline bool validState(const State& s){return s.initialized==1&&s.silverUnlocked<=1&&std::isfinite(s.normalDay)&&std::isfinite(s.silverDay)&&std::isfinite(s.goldGunDay)&&s.normalDay>=0&&s.silverDay>=0&&s.goldGunDay>=0;}
// v5 appends explicit flags instead of reusing padding or resetting a legacy
// merchant's clock. partsReady is saved so loading/reopening never rerolls stock.
struct SavedStateV5 {State merchant;std::uint32_t ammoMigrated=0,partsReady=0;};
static_assert(sizeof(SavedStateV5)==40);
inline bool validState(const SavedStateV5& s){return validState(s.merchant)&&s.ammoMigrated<=1&&s.partsReady<=1;}
inline std::optional<SavedStateV5> decodeSaved(unsigned version,const void* data,std::size_t size){
 if(!data)return std::nullopt;
 SavedStateV5 saved{};
 if((version==1||version==2)&&size==sizeof(LegacyState)){
  LegacyState old{};std::memcpy(&old,data,size);saved.merchant=migrate(old);saved.ammoMigrated=version==2;
 }else if((version==3||version==4)&&size==sizeof(State)){
  std::memcpy(&saved.merchant,data,size);saved.ammoMigrated=version==4;
 }else if(version==5&&size==sizeof(SavedStateV5)){
  std::memcpy(&saved,data,size);
 }else return std::nullopt;
 if(!validState(saved))return std::nullopt;
 saved.merchant.gunMask&=merchantMask;
 return saved;
}

struct Restock {std::uint64_t guns=0;bool normal=false,silver=false,gold=false;};
inline std::uint64_t eligibleGuns(unsigned level) {
 std::uint64_t mask=0;for(unsigned i=0;i<merchantGuns.size();++i)if(merchantGuns[i].available&&level>=merchantGuns[i].level)mask|=std::uint64_t{1}<<i;return mask;
}
// (0.99.6): with the Marksmanship module installed, Haze's T2/T3 stock (guns and the matching
// upgrade kit) unlocks at Marksmanship 30/50 instead of player level 10/15. A gun's tier is its sale level
// (1/10/15 = T1/T2/T3; every active catalog gun uses one of these).
struct Progress {unsigned playerLevel=0;bool marksmanship=false;unsigned marksmanshipLevel=0;};
inline constexpr unsigned saleTier(unsigned saleLevel){return saleLevel>=15?3:saleLevel>=10?2:1;}
inline constexpr bool tierUnlocked(unsigned tier,const Progress& p){
 if(p.marksmanship)return p.marksmanshipLevel>=(tier>=3?50u:tier==2?30u:0u);
 return p.playerLevel>=(tier>=3?15u:tier==2?10u:1u);
}
inline std::uint64_t eligibleGuns(const Progress& p) {
 if(!p.marksmanship)return eligibleGuns(p.playerLevel);
 std::uint64_t mask=0;for(unsigned i=0;i<merchantGuns.size();++i)if(merchantGuns[i].available&&tierUnlocked(saleTier(merchantGuns[i].level),p))mask|=std::uint64_t{1}<<i;return mask;
}
inline std::uint64_t tierGuns(unsigned tier) {
 std::uint64_t mask=0;for(unsigned i=0;i<merchantGuns.size();++i)if(merchantGuns[i].available&&saleTier(merchantGuns[i].level)==tier)mask|=std::uint64_t{1}<<i;return mask;
}
inline Restock advance(State& state,float now,const Progress& progress,bool silverEligible) {
 Restock out{};if(!std::isfinite(now)||now<0)return out;
 const auto eligible=eligibleGuns(progress);
 state.gunMask&=eligible; // Re-evaluate edited tiers without changing serialized slot positions.
 if(!state.initialized){state={1,eligible,silverEligible?1u:0u,now,now,now};return {eligible,true,silverEligible,true};}
 // Moving the game clock backward must not duplicate purchases on every activation.
 if(now<state.normalDay)state.normalDay=now;
 if(now<state.silverDay)state.silverDay=now;
 if(now<state.goldGunDay)state.goldGunDay=now;
 out.guns=eligible&~state.gunMask;state.gunMask|=eligible;
 if(now-state.normalDay>=1.f){out.normal=true;state.normalDay=now;}
 if(silverEligible&&(!state.silverUnlocked||now-state.silverDay>=1.f)){out.silver=true;state.silverUnlocked=1;state.silverDay=now;}
 if(now-state.goldGunDay>=1.f){out.guns|=eligible;out.gold=true;state.goldGunDay=now;}
 return out;
}
inline Restock advance(State& s,float now,unsigned level,bool silverEligible){return advance(s,now,Progress{level},silverEligible);}
inline Restock advance(State& s,float now,unsigned level){return advance(s,now,level,level>=10);}
inline int topup(int count,int target){return count<target?target-count:0;}
}
