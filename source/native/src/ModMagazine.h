#pragma once
#include "Magazine.h"
#include <array>
#include <cstddef>
#include <cstdint>

// magazine owners. Owner 0 is the gun type's shared ledger slot (every
// unmodified copy, as before); owner id > 0 is one modified gun instance with its own
// loaded rounds and capacity. Same transition rules as ufg::selectMagazine: an
// authorized shot finishes against its owner first; the leaving owner is cancelled,
// unequipped (overflow dropped) and stored; the next owner is restored with a
// sequence above the previous one.
namespace hazeMods {
// a pump owes its stroke after the final shell even with an empty tube; finishChecked, the
// ammo change and the shared pump load keep it. Magazine::restore applies the bolt rule (no rounds, nothing to cycle),
// so a pump magazine re-applies the obligation it was stored or saved with. With rounds left restore already kept it.
inline void keepPumpObligation(ufg::Magazine& m,bool savedCycle,bool savedCycleBlocked){
 if(savedCycle&&!m.needsCycle){m.needsCycle=true;m.cycleBlocked=savedCycleBlocked;}
}
template<std::size_t N,class Store>
bool selectOwner(ufg::Magazine& current,std::array<ufg::Magazine,N>& bank,std::size_t& active,std::uint32_t& activeId,
                 std::size_t target,std::uint32_t targetId,int targetCapacity,Store&& store,bool pump=false){
 if(target>=N||(current.pending&&current.authorized))return false;
 if(target==active&&targetId==activeId)return true;
 current.cancel();current.invalidateUnstarted();current.unequip();
 if(activeId)store(activeId)=current;else bank[active]=current;
 const auto previous=current.sequence;
 active=target;activeId=targetId;
 current=targetId?store(targetId):bank[target];
 if(targetId)current.capacity=targetCapacity;      // the shared slot keeps its table capacity
 const bool cycle=current.needsCycle,blocked=current.cycleBlocked,owed=current.afterLoadOwed;
 current.restore(current.loaded,previous,current.shots,current.fault,cycle,blocked);
 current.afterLoadOwed=owed&&current.needsCycle;   // (review C M-1): restore clears it; the tube afterload close stays owed
 if(pump)keepPumpObligation(current,cycle,blocked);   // (C13-O01): only a pump owner
 return true;
}
// Parts changed on the gun being held (modify-while-equipped is allowed): the
// rule empties the magazine (inventory ammo is untouched, rounds were
// only reserved) and the new capacity applies. Refused while a shot is authorized.
inline bool resetForChangedParts(ufg::Magazine& m,int capacity){
 if(m.pending&&m.authorized)return false;
 m.cancel();m.invalidateUnstarted();m.loaded=0;m.needsCycle=false;m.cycleBlocked=false;m.capacity=capacity;
 return true;
}
}
