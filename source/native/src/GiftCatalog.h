#pragma once
#include "MerchantCatalog.h"
#include "Variants.h"
#include <vector>
namespace hazeStory {
// Same catalog as merchant availability. Retired/non-sale records never enter
// the gift pool. A new T1 catalog weapon needs no additional gift-list edit.
inline constexpr std::array<std::int32_t,6> giftRounds{120,120,120,80,60,80};
struct GiftSet {unsigned weapon,ammo;std::int32_t rounds;};
template<class IsTierOne> std::vector<GiftSet> giftCatalog(IsTierOne tierOne){
    std::vector<GiftSet> result;
    for(const auto& row:merchantGuns){
        if(!row.available||!tierOne(row.local))continue;
        for(const auto& v:variants)if(v.id==row.local&&v.cal<giftRounds.size()){
            result.push_back({row.local,hazeAmmo::standard(v.cal),giftRounds[v.cal]});break;
        }
    }
    return result;
}
}
