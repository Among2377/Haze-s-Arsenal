#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <numeric>
#include <optional>
#include <vector>

// Six distinct purchase products, one each (user: was three; five slot kits + the paint kit). Products (not per-gun effects)
// have equal probability. The adapter supplies uniform [0,bound) draws.
namespace hazeMerchantParts {
inline constexpr std::size_t stockCount=6,maxProducts=64,maxOwned=128;   // the minimum product count; every product (seven core kits incl. the receiver + pack kits) is sold once per restock (MerchantBridge::replaceParts)
// review M5: the restock runs with the five slot kits alone (a 0.99.8 ESP without the paint /
// receiver kits); the extra kits are sold when the ESP has them.
inline constexpr std::size_t minimumProducts=5;
inline bool due(bool ready,bool merchandiseReset){return !ready||merchandiseReset;}
template<class Choose>
std::optional<std::array<std::size_t,stockCount>> select(std::size_t products,Choose&& choose){
 if(products<stockCount||products>maxProducts)return std::nullopt;
 std::vector<std::size_t> bag(products);std::iota(bag.begin(),bag.end(),0);
 std::array<std::size_t,stockCount> out{};
 for(std::size_t i=0;i<stockCount;++i){
  const auto offset=choose(products-i);
  if(offset>=products-i)return std::nullopt;
  std::swap(bag[i],bag[i+offset]);out[i]=bag[i];
 }
 return out;
}

inline bool validTarget(const std::vector<int>& target,std::size_t expected=stockCount){   // expected count
 if(target.empty()||target.size()>maxOwned)return false;
 std::size_t total=0;
 for(int n:target){if(n<0||n>1)return false;total+=static_cast<std::size_t>(n);}
 return total==expected;
}
inline bool validCounts(const std::vector<int>& counts,std::size_t size){
 return counts.size()==size&&std::all_of(counts.begin(),counts.end(),[](int n){return n>=0;});
}
enum class Result{ok,invalid,mutationFailed,rollbackFailed};
// Snapshots contain ONLY the explicitly owned ordinary-part forms. The engine
// adapter reads one inventory snapshot per stage; no form lookup or saved pointer
// is involved. A failed removal/addition cannot mark a failed restock complete.
template<class Read,class Remove,class Add>
Result replace(const std::vector<int>& target,Read&& read,Remove&& remove,Add&& add,std::size_t expected=stockCount){
 if(!validTarget(target,expected))return Result::invalid;
 const auto before=read();if(!validCounts(before,target.size()))return Result::invalid;
 const auto rollback=[&]{
  const auto current=read();if(!validCounts(current,target.size()))return false;
  for(std::size_t i=0;i<target.size();++i){
   if(current[i]>before[i])remove(i,current[i]-before[i]);
   else if(current[i]<before[i])add(i,before[i]-current[i]);
  }
  const auto restored=read();return validCounts(restored,target.size())&&restored==before;
 };
 for(std::size_t i=0;i<before.size();++i)if(before[i])remove(i,before[i]);
 const auto empty=read();
 if(!validCounts(empty,target.size())||std::any_of(empty.begin(),empty.end(),[](int n){return n!=0;}))
  return rollback()?Result::mutationFailed:Result::rollbackFailed;
 for(std::size_t i=0;i<target.size();++i)if(target[i])add(i,target[i]);
 const auto after=read();
 if(!validCounts(after,target.size())||after!=target)
  return rollback()?Result::mutationFailed:Result::rollbackFailed;
 return Result::ok;
}
}
