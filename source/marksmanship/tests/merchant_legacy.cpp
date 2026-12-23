#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <type_traits>

// No engine or skill methods are available here: adding a callback-side state
// read, mutex or framework dependency must fail this standalone compile.
namespace RE {
class Actor { public: unsigned sentinel=11; };
class InventoryEntryData { public: unsigned sentinel=22; };
class GFxValue { public: unsigned sentinel=33; };
}
#include "MerchantDiscount.h"

using LegacyCallback=float(*)(RE::Actor*,RE::InventoryEntryData*,std::uint16_t,RE::GFxValue&,bool);
static_assert(std::is_same_v<decltype(&HazeMarksmanshipBuyPrice),LegacyCallback>);

int main(){
    unsigned checks=0;
    const auto require=[&](bool ok){++checks;if(!ok){std::cerr<<"legacy merchant callback check failed\n";std::exit(1);}};
    RE::Actor trader;
    RE::InventoryEntryData entry;
    RE::GFxValue quote;
    for(bool buying:{false,true})for(unsigned level:{0u,1u,100u,65535u})
        for(bool haveTrader:{false,true})for(bool haveEntry:{false,true}){
            require(HazeMarksmanshipBuyPrice(haveTrader?&trader:nullptr,
                haveEntry?&entry:nullptr,static_cast<std::uint16_t>(level),quote,buying)==1.f);
            require(trader.sentinel==11&&entry.sentinel==22&&quote.sentinel==33);
        }
    // Multiple stale registrations remain neutral; a separate mod's multiplier
    // is preserved instead of being reset or compounded by Haze.
    for(float original:{0.f,.5f,1.f,2.f,10.f}){
        float combined=original;
        for(unsigned duplicate=0;duplicate<32;++duplicate){
            combined*=HazeMarksmanshipBuyPrice(&trader,&entry,100,quote,true);
            require(combined==original);
        }
    }
    std::cout<<checks<<" legacy callback neutrality and ABI checks passed\n";
}
