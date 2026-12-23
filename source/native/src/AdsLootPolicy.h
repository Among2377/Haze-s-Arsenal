#pragma once
namespace hazeADS {
// An edge-owned block: unchanged states never call another plugin per frame.
// Releasing our owner token must not re-enable another plugin's block.
struct LootBlockLease {
    bool owned=false;
    template<class Disable,class Enable> void sync(bool available,bool want,Disable disable,Enable enable){
        if(!available||owned==want)return;
        owned=want; // set before callbacks, which may dispatch menu events
        if(want)disable();else enable();
    }
};
}
