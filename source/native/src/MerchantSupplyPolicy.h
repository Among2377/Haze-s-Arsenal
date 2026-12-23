#pragma once
#include "MerchantPolicy.h"
#include "AmmoCatalog.h"
#include <algorithm>
#include <array>
#include <limits>

namespace hazeMerchant {
inline constexpr std::int32_t ammoTarget=2000,goldTarget=4000;
inline constexpr std::uint32_t kitMask=3; // catalog order: T2, T3; independent of gun receipt bits

enum class DailyStockKind { buyback, gunOrKit, normalAmmo, silverAmmo, partsOrGold };

// First supply has no prior daily stock to rotate. The existing gold/gun clock
// consumes a real daily rotation before any retry can repeat the cleanup.
inline constexpr bool rotateBuybacks(bool previouslyInitialized, const Restock& plan) {
 return previouslyInitialized && plan.gold;
}

inline constexpr int dailyBuybackRemoval(DailyStockKind kind, int count, bool protectedEntry, bool silverUnlocked) {
 if(protectedEntry||count<=0||kind==DailyStockKind::partsOrGold)return 0;
 // Fungible ammo cannot be attributed to a sale by item instance. Retain its
 // normal allowance; the existing supply receipts fill any remaining deficit.
 if(kind==DailyStockKind::normalAmmo||(kind==DailyStockKind::silverAmmo&&silverUnlocked))
  return std::max(0,count-ammoTarget);
 // Replace guns and kits so sold copies with the same FormID (including modified
 // weapons) cannot be mistaken for a newly supplied item.
 return count;
}

// A nonzero debt is an unfinished supply receipt, not a stock count. -1 means
// that a missing/not-yet-read form still needs its first inventory snapshot.
// Positive debt is fixed after that snapshot: buying a partially delivered
// stack before a retry must not turn the retry into a fresh top-up.
struct SupplyReceipts {
 std::uint64_t pendingGuns=0;
 std::array<std::int32_t,hazeAmmo::count> normalDebt{},silverDebt{};
 std::int32_t goldDebt=0;
 std::uint32_t pendingKits=0,unlockedKits=0;
};
static_assert(sizeof(SupplyReceipts)==72);
struct SavedStateV6 {
 State merchant;
 std::uint32_t ammoMigrated=0,partsReady=0;
 SupplyReceipts supply;
};
static_assert(sizeof(SavedStateV6)==112);
static_assert(offsetof(SavedStateV6,supply)==sizeof(SavedStateV5));
inline constexpr bool validDebt(std::int32_t debt,std::int32_t target){return debt>=-1&&debt<=target;}
inline bool validState(const SupplyReceipts& s){
 if((s.pendingGuns&~merchantMask)||(s.pendingKits&~kitMask)||(s.unlockedKits&~kitMask)||!validDebt(s.goldDebt,goldTarget))return false;
 for(auto debt:s.normalDebt)if(!validDebt(debt,ammoTarget))return false;
 for(auto debt:s.silverDebt)if(!validDebt(debt,ammoTarget))return false;
 return true;
}
inline bool validState(const SavedStateV6& s){
 return validState(s.merchant)&&!(s.merchant.gunMask&~merchantMask)&&s.ammoMigrated<=1&&s.partsReady<=1&&validState(s.supply);
}
inline std::optional<SavedStateV6> decodeSupplySaved(unsigned version,const void* data,std::size_t size){
 if(!data)return std::nullopt;
 SavedStateV6 saved{};
 if(version==6){
  if(size!=sizeof(saved))return std::nullopt;
  std::memcpy(&saved,data,size);
 }else{
  const auto old=decodeSaved(version,data,size);if(!old)return std::nullopt;
  saved.merchant=old->merchant;saved.ammoMigrated=old->ammoMigrated;saved.partsReady=old->partsReady;
  // Before v6 there is no evidence that an acknowledged zero count was an
  // AddObject failure rather than a normal purchase. Preserve that sold-out
  // state and every saved clock; only a genuine future unlock/daily cycle may
  // request stock. Kit receipts are inferred from the old unlocked gun tiers.
  for(unsigned k=0;k<2;++k)if(saved.merchant.gunMask&tierGuns(k+2))saved.supply.unlockedKits|=1u<<k;
 }
 return validState(saved)?std::optional<SavedStateV6>{saved}:std::nullopt;
}

// The existing dates now denote the cycle that was scheduled. Completion is
// recorded separately, per item, in SupplyReceipts. This lets healthy stock
// use its normal daily clock even when a different form remains unavailable.
// Calling this repeatedly at one date is idempotent for every debt snapshot.
inline Restock scheduleSupply(State& state,SupplyReceipts& supply,float now,const Progress& progress,bool silverEligible){
 if(!std::isfinite(now)||now<0)return {};
 const auto completed=state.gunMask;
 auto proposed=state;
 const auto due=advance(proposed,now,progress,silverEligible);
 const auto eligible=eligibleGuns(progress);
 state=proposed;
 state.gunMask=completed&eligible; // advance() may plan a gun; only confirmGun acknowledges it
 supply.pendingGuns=(supply.pendingGuns|due.guns)&eligible;
 if(due.normal)supply.normalDebt.fill(-1);
 if(due.silver)supply.silverDebt.fill(-1);
 if(due.gold)supply.goldDebt=-1;
 std::uint32_t eligibleKits=0;
 for(unsigned k=0;k<2;++k)if(tierUnlocked(k+2,progress))eligibleKits|=1u<<k;
 supply.unlockedKits&=eligibleKits;
 supply.pendingKits&=eligibleKits;
 supply.pendingKits|=eligibleKits&~supply.unlockedKits;
 if(due.gold)supply.pendingKits|=eligibleKits;
 return due;
}
inline bool hasPendingSupply(const SupplyReceipts& s){
 if(s.pendingGuns||s.pendingKits||s.goldDebt)return true;
 for(auto debt:s.normalDebt)if(debt)return true;
 for(auto debt:s.silverDebt)if(debt)return true;
 return false;
}
inline void confirmGun(State& state,SupplyReceipts& supply,unsigned index){
 if(index>=merchantGuns.size())return;
 const auto bit=std::uint64_t{1}<<index;
 if(!(supply.pendingGuns&bit))return;
 state.gunMask|=bit;supply.pendingGuns&=~bit;
}
inline void confirmKit(SupplyReceipts& supply,unsigned index){
 if(index>=2)return;
 const auto bit=1u<<index;
 if(!(supply.pendingKits&bit))return;
 supply.unlockedKits|=bit;supply.pendingKits&=~bit;
}
inline std::int32_t supplyRequest(std::int32_t& debt,int observed,int target){
 const auto missing=topup(std::max(0,observed),target);
 if(!missing)debt=0; // stock independently supplied elsewhere is already sufficient
 else if(debt==-1)debt=missing;
 // A parallel supplier can reduce our current target deficit. Do not exceed
 // it, and do not increase the fixed debt when purchases increase the deficit.
 debt=std::min(std::max(0,debt),missing);
 return debt;
}
inline std::int32_t confirmSupply(std::int32_t& debt,int before,int after,int attempted){
 if(debt<=0||attempted<=0)return 0;
 const auto delta=static_cast<std::int64_t>(after)-before;
 const auto confirmed=static_cast<std::int32_t>(std::clamp<std::int64_t>(delta,0,std::min(debt,attempted)));
 debt-=confirmed;
 return confirmed;
}
}
