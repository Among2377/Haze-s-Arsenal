#pragma once
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <optional>

namespace ufg {
struct MagazineRecoveryRequest {
    std::uint64_t session=0;
    std::uint32_t weapon=0,owner=0;
};
// MCM submits on a VM thread. The main thread retains one request until its
// menus have closed, then consumes it once against the captured gun owner.
class MagazineRecoveryQueue {
    std::optional<MagazineRecoveryRequest> queued;
public:
    void request(MagazineRecoveryRequest value){queued=value;}
    std::optional<MagazineRecoveryRequest> take(bool menuBlocked){
        if(menuBlocked)return {};
        auto value=queued;queued.reset();return value;
    }
};
// No engine pointers or wall clock: this is also the executable test target.
struct Magazine {
    int loaded=0, capacity=30;
    int overflowLimit=0; // explicit perk allowance; does not change normal refill
    int chamberLimit=0;  // step 4c: 1 = a round may stay chambered beyond capacity (closed bolt)
    int chamber() const { return std::clamp(chamberLimit,0,1); }
    bool discardOverflowOnFinish=false;
    std::uint32_t sequence=1000, pending=0, shots=0;
    bool authorized=false, reloading=false, attached=false, ended=false, fault=false;
    bool needsCycle=false, cycling=false, cycleBlocked=false;
    bool afterLoadOwed=false;   // the owed cycle is the tube afterload close (PHASE afterload)
    double elapsed=0, minimum=2.4, cooldown=0, shotAge=0;
    double frameRemainder=0, remainderAge=0, lastInterval=0; bool continuous=false;
    void stopCadence(){frameRemainder=remainderAge=0;continuous=false;}
    void unequip() {
        if(pending&&authorized){discardOverflowOnFinish=true;return;}
        loaded=std::min(loaded,capacity+chamber());discardOverflowOnFinish=false;   // the chambered round stays with the gun
    }
    bool refillUpToCapacity(int stock,int amount) {
        const int before=loaded;
        // A normal refill may not create overflow or discard existing Casket
        // rounds. Inventory remains the upper bound; only firing consumes it.
        loaded=std::min(std::max(0,stock),std::max(loaded,std::min(capacity,loaded+std::max(0,amount))));
        return loaded>before;
    }
    void advance(double dt) {
        if(!std::isfinite(dt)||dt<=0)return;
        // Retain only frame quantization, never add overdue VM time to it.
        // A late completion may use that one remainder for at most one shot
        // interval (100 ms maximum). Hitches never accumulate catch-up shots.
        if(dt>.1)stopCadence();
        else if(continuous){
            if(cooldown>0){frameRemainder=std::max(0.0,dt-cooldown);remainderAge=0;}
            else if(frameRemainder>0){
                remainderAge+=dt;
                if(remainderAge>std::min(.1,lastInterval))stopCadence();
            }
        }
        cooldown=std::max(0.0,cooldown-dt);
        if(cooldown<1e-9)cooldown=0;
        if(reloading)elapsed+=dt;if(pending)shotAge+=dt;
    }
    bool startReload(int stock, double seconds) {
        if(fault||pending||reloading||stock<=loaded||loaded>=capacity+chamber()) return false;
        stopCadence();cycling=false;reloading=true; attached=false; ended=false; elapsed=0; minimum=seconds; return true;
    }
    bool startCycle(double seconds) {
        if(fault||pending||reloading||!needsCycle||loaded<=0)return false;
        stopCadence();cycleBlocked=false;cycling=true;reloading=true;attached=ended=false;elapsed=0;minimum=seconds;return true;
    }
    bool complete(int stock) {
        if(!reloading||!attached||!ended||elapsed<minimum||fault) return false;
        // Step 4c: a live round still in the chamber (no action owed) is kept on top of the new magazine.
        if(!cycling)loaded=std::min(capacity+(chamber()>0&&loaded>0&&!needsCycle?1:0),std::max(0,stock));
        needsCycle=false;cycleBlocked=false;cycling=false;reloading=false; attached=false; ended=false; return true;
    }
    void cancel() { stopCadence(); if(needsCycle)cycleBlocked=true; reloading=false;cycling=false; attached=false; ended=false; elapsed=0; }
    std::uint32_t request(int stock, double interval, bool automatic=false) {
        loaded=std::min(loaded,std::max(0,stock));
        if(fault||reloading||needsCycle||pending||cooldown>0||loaded<=0) return 0;
        if(!std::isfinite(interval)||interval<=0)return 0;
        pending=++sequence; authorized=false; shotAge=0;
        cooldown=interval-(automatic&&continuous?std::min(frameRemainder,interval*.5):0);
        continuous=automatic;lastInterval=interval;frameRemainder=remainderAge=0;return pending;
    }
    bool authorize(std::uint32_t token) {
        if(!token||token!=pending||authorized||fault||reloading||loaded<=0) return false;
        --loaded; authorized=true; return true;
    }
    bool finish(std::uint32_t token, int consumed) {
        if(!token||token!=pending) return false;
        if(authorized) { if(consumed!=1) fault=true; else ++shots; }
        pending=0; authorized=false;if(discardOverflowOnFinish)unequip();return !fault;
    }
    void invalidateUnstarted() { if(!authorized) pending=0; }
    bool recoverFault() {
        if(!fault||pending)return false;
        restore(0,sequence,shots,false);
        return true;
    }
    void restore(int count, std::uint32_t savedSequence, std::uint32_t savedShots, bool savedFault, bool savedCycle=false,bool savedCycleBlocked=false) {
        loaded=std::clamp(count,0,capacity+std::clamp(overflowLimit,0,10)+chamber()); sequence=std::max(sequence,savedSequence)+1000;
        shots=savedShots; pending=0; authorized=false;discardOverflowOnFinish=false; cancel(); cooldown=0; fault=savedFault;needsCycle=savedCycle&&loaded>0;cycleBlocked=needsCycle&&savedCycleBlocked;afterLoadOwed=false;
    }
};
}
