#pragma once
#include "../../shared/HazeText.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

// User decision: one matching kit, no gold, one tier per operation.
// These stable local IDs are shared with project/weapon_mods/upgrade_kits.json.
namespace hazeUpgradeKits {
struct Kit{std::uint8_t nextTier;std::uint32_t local;const char* name;int value;};
inline constexpr std::array<Kit,2> catalog{{
 {2,0x3520,HZK("T2 총기 개량 키트"),3000},
 {3,0x3521,HZK("T3 총기 개량 키트"),6000}
}};
inline constexpr std::optional<std::size_t> forCurrentTier(unsigned tier){
 for(std::size_t i=0;i<catalog.size();++i)if(catalog[i].nextTier==tier+1)return i;
 return std::nullopt;
}
enum class Result{ok,unavailable,missing,consumptionFailed,commitFailed};

// All callbacks execute synchronously on the game thread. Check the inventory delta
// before changing the weapon. A failed remove never upgrades a gun for free; a failed
// commit returns the consumed kit. No gold callback or hidden currency cost exists.
template<class Count,class Remove,class Restore,class Commit>
Result transact(bool available,Count count,Remove remove,Restore restore,Commit commit){
 if(!available)return Result::unavailable;
 const int before=count();if(before<1)return Result::missing;
 remove(1);
 const int after=count();
 if(after!=before-1){
  if(after<before)restore(before-after);
  return Result::consumptionFailed;
 }
 if(!commit()){restore(1);return Result::commitFailed;}
 return Result::ok;
}
}
