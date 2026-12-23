#include "MarksmanshipMerchantPolicy.h"   // renamed (native has its own MerchantPolicy.h)
#include <cstdlib>
#include <cmath>
#include <iostream>
#include <type_traits>
using namespace haze::marksmanship;
static_assert(std::is_same_v<decltype(&merchantBuyMultiplier),float(*)(bool,bool,bool,unsigned) noexcept>);
int main(){
    unsigned checks=0;
    const auto require=[](bool ok){if(!ok){std::cerr<<"merchant policy check failed\n";std::exit(1);}};
    const auto close=[&](float a,float b){require(std::abs(a-b)<.000001f);++checks;};
    // All earlier-rank retention patterns choose exactly the highest rank.
    for(unsigned mask=0;mask<8;++mask){
        std::array<bool,3> owned{bool(mask&1),bool(mask&2),bool(mask&4)};
        const unsigned expected=mask&4?3:mask&2?2:mask&1?1:0;
        require(merchantOwnedRank(owned)==expected);++checks;
        constexpr std::array price{1.f,.8f,.65f,.5f};
        close(merchantBuyMultiplier(true,true,true,merchantOwnedRank(owned)),price[expected]);
    }
    // All Haze stock is eligible. The remaining guards preserve the original
    // price for sell-to-Haze, buy-from-other-vendors and unavailable effects.
    // The function's signature intentionally has no item-category gate.
    for(unsigned guards=0;guards<8;++guards)for(unsigned rank=0;rank<6;++rank){
        const bool buying=guards&1,ready=guards&2,haze=guards&4;
        const float got=merchantBuyMultiplier(buying,ready,haze,rank);
        constexpr std::array values{.8f,.65f,.5f};
        close(got,guards==7&&rank>=1&&rank<=3?values[rank-1]:1.f);
    }
    // MCM/base-price multipliers compose once; no underlying item value edit.
    for(float mcm:std::array{0.f,.5f,1.f,2.f,10.f}){
        close(100.f*mcm*merchantBuyMultiplier(true,true,true,1),80.f*mcm);
        close(100.f*mcm*merchantBuyMultiplier(true,true,true,2),65.f*mcm);
        close(100.f*mcm*merchantBuyMultiplier(true,true,true,3),50.f*mcm);
    }
    std::cout<<checks<<" merchant all-stock reference and rank checks passed\n";
}
