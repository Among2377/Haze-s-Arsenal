#pragma once
#include "Variants.h"
#include <cstddef>
#include <cstdint>
#include <vector>
namespace hazeCarry {
// the same rule over every long-gun slot (core rows, then registered and
// pack guns): the equipped one, else the previous one while still favourited, else the first favourited in slot order.
inline constexpr std::size_t noneSlot=static_cast<std::size_t>(-1);
inline std::size_t chooseSlot(std::size_t equipped,std::size_t previous,const std::vector<bool>& isLong,const std::vector<bool>& favourite){
 auto ok=[&](std::size_t s){return s<isLong.size()&&isLong[s];};
 if(ok(equipped))return equipped;
 if(ok(previous)&&previous<favourite.size()&&favourite[previous])return previous;
 for(std::size_t s=0;s<isLong.size()&&s<favourite.size();++s)if(isLong[s]&&favourite[s])return s;
 return noneSlot;
}
// what the back items draw. other = the first favourited long gun that is not the
// primary. A long gun in the hand (primary == equipped): left = other, right = the gun in the hand; else left = primary, right = other.
struct BackSlots{std::size_t left=noneSlot,right=noneSlot;};
inline BackSlots chooseBack(std::size_t equipped,std::size_t primary,const std::vector<bool>& isLong,const std::vector<bool>& favourite){
 std::size_t other=noneSlot;
 for(std::size_t s=0;s<isLong.size()&&s<favourite.size();++s)if(isLong[s]&&favourite[s]&&s!=primary){other=s;break;}
 const bool inHand=equipped!=noneSlot&&equipped==primary;
 return inHand?BackSlots{other,primary}:BackSlots{primary,other};
}
// The IED primary value of a new pack form: 0x100000 + its local FormID (core ids are below 0x2000).
inline constexpr float packPrimaryValue(std::uint32_t local){return static_cast<float>(0x100000u+(local&0xFFFFFu));}
inline constexpr bool longGun(unsigned i){return i<variantDefaults.size()&&variantDefaults[i].cal!=2;}
inline constexpr unsigned none=variantDefaults.size();
inline unsigned choose(unsigned equipped,unsigned previous,std::uint64_t favorites){
 if(longGun(equipped))return equipped;
 if(longGun(previous)&&(favorites&(std::uint64_t{1}<<previous)))return previous;
 for(unsigned i=0;i<variantDefaults.size();++i)if(longGun(i)&&(favorites&(std::uint64_t{1}<<i)))return i;
 return none;
}
}
