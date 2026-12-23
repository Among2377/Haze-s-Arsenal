#pragma once
#include <algorithm>
namespace ufg {
enum class HudStatus { ready, reloading, wrongAmmo, empty, noAmmo, fault, needCycle };
inline HudStatus hudStatus(int loaded,int stock,bool compatible,bool reloading,bool fault,bool needCycle=false) {
    if(fault)return HudStatus::fault;
    if(!compatible)return HudStatus::wrongAmmo;
    if(reloading)return HudStatus::reloading;
    if(stock<=0)return HudStatus::noAmmo;
    if(loaded<=0)return HudStatus::empty;
    if(needCycle)return HudStatus::needCycle;
    return HudStatus::ready;
}
// Inventory count includes loaded rounds. This is display-only: no inventory
// mutation and no change to firing/reload/overflow accounting.
inline int reserveAmmo(int loaded,int inventory){return std::max(0,inventory-std::max(0,loaded));}
inline int hudRounds(int loaded,int stock,int capacity=30,int overflowLimit=0) {return std::clamp(std::min(loaded,stock),0,capacity+std::clamp(overflowLimit,0,10));}
struct HudClock {
    double elapsed=0;
    bool advance(double dt) {
        elapsed+=std::clamp(dt,0.0,.25);
        if(elapsed<.05)return false;
        elapsed=0;return true;
    }
};
}
