#pragma once
#include <algorithm>
#include <cmath>
#include <string_view>

namespace ufg {
// These are observed actor/graph transitions, never writes to ActorState or
// guesses based on an idle pose. JumpFall also covers walking off a ledge.
struct ReloadMotion {
    bool midair=false,jumping=false,swimming=false,mounted=false;
    bool ragdoll=false,killmove=false,furniture=false,sprinting=false;
};
inline bool interruptsReload(ReloadMotion state) {
    return state.midair||state.jumping||state.swimming||state.mounted||
        state.ragdoll||state.killmove||state.furniture||state.sprinting;
}
inline bool reloadMotionEvent(std::string_view tag) {
    return tag=="jumpstandingstart"||tag=="jumpdirectionalstart"||tag=="jumpup"||
        tag=="jumpfall"||tag=="jumpfalldirectional"||tag=="swimstart"||
        tag=="ragdoll"||tag=="idlefurniturestart";
}
inline bool cancelOnReloadPress(bool reloading,bool exitBlend,bool chain) {
    return reloading||exitBlend||chain;
}

// Only decides when to CANCEL. It cannot attach, finish, refill or waive a
// minimum duration. Actual magazine/shell/pump proof remains in its owner.
class ReloadRecovery {
    double deadline_=0,graphStopAt_=-1;
public:
    enum class Result {keep,graphExitedWithoutProof,proofTimeout};
    static constexpr double exitGrace=.35,entryGrace=.15,completionGrace=.75;
    void clear(){deadline_=0;graphStopAt_=-1;}
    void begin(double expectedLength,double minimum,bool individualRounds) {
        const auto length=std::isfinite(expectedLength)&&expectedLength>0?expectedLength:2.4;
        const auto min=std::isfinite(minimum)&&minimum>0?minimum:0.0;
        deadline_=std::max(length,min)+completionGrace;
        // A continuous shell clip includes opening + up to seven insertions;
        // the table may describe one insertion rather than that whole clip.
        if(individualRounds)deadline_=std::max(8.0,deadline_);
        graphStopAt_=-1;
    }
    void restart(){graphStopAt_=-1;}
    bool graphStopped(double elapsed,bool startPending) {
        if(deadline_<=0||startPending||!std::isfinite(elapsed)||elapsed<entryGrace)return false;
        // Repeated exit notifications cannot keep extending the grace period.
        if(graphStopAt_<0)graphStopAt_=elapsed;
        return true;
    }
    Result evaluate(bool reloading,bool startPending,double elapsed,bool completeProof) {
        if(!reloading){clear();return Result::keep;}
        if(startPending||deadline_<=0||!std::isfinite(elapsed)||elapsed<0)return Result::keep;
        if(elapsed>deadline_)return Result::proofTimeout;
        // Normal crossbow graph reloadStop can precede the native minimum.
        // Existing complete proof must survive that normal exit without cancel.
        if(!completeProof&&graphStopAt_>=0&&elapsed-graphStopAt_>=exitGrace)
            return Result::graphExitedWithoutProof;
        return Result::keep;
    }
    double deadline()const{return deadline_;}
    bool graphExited()const{return graphStopAt_>=0;}   // a reloadStop seen during this reload
};
}
