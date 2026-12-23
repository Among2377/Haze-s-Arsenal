#pragma once
#include "ShotgunPolicy.h"
#include <charconv>
#include <string_view>

namespace hazeShotgun {
// One uninterrupted clip contains the opening insertion and six repeat
// insertions. Proof is retained by ordinal: at low FPS several notifications
// can arrive before the native update. Time alone never grants a shell.
inline constexpr unsigned feedSlots=16;   // event ordinals parsed / proved (pack FEED slots up to 16; Example Lever = 10)
// a clip may hold any number of insert cycles (core tube clips: 16). When the next ordinal's
// insert does not come within max(1 s, 1.5 x the last cycle) after the last End, the clip has no more cycles: the reload
// ends normally (proven shells kept). cycle = seconds between the last two Ends (0 = unknown: 2 s window).
inline constexpr double clipOutWindow(double cycle){return cycle>0&&cycle<10?std::clamp(1.5*cycle,1.0,4.0):2.0;}
inline constexpr bool clipOutOfInserts(double sinceLastEnd,double cycle){return sinceLastEnd>clipOutWindow(cycle);}
struct FeedEvent { View view; unsigned ordinal; bool insert; };
inline std::optional<FeedEvent> parseFeedEvent(std::string_view tag) {
    bool insert=false;
    if(tag.starts_with("hazefeedinsert_")){insert=true;tag.remove_prefix(15);}
    else if(tag.starts_with("hazefeedend_"))tag.remove_prefix(12);
    else return {};
    if(tag.size()<4||tag[2]!='_')return {};
    View view;
    if(tag.substr(0,2)=="fp")view=View::FirstPerson;
    else if(tag.substr(0,2)=="tp")view=View::ThirdPerson;
    else return {};
    tag.remove_prefix(3);unsigned ordinal=0;
    const auto result=std::from_chars(tag.data(),tag.data()+tag.size(),ordinal);
    if(result.ec!=std::errc{}||result.ptr!=tag.data()+tag.size()||!ordinal||ordinal>feedSlots)return {};
    return FeedEvent{view,ordinal,insert};
}
class FeedProof {
    unsigned inserts_=0,ends_=0;
public:
    void clear(){inserts_=ends_=0;}
    bool record(FeedEvent e,View view) {
        if(e.view!=view||!e.ordinal||e.ordinal>feedSlots)return false;
        auto& mask=e.insert?inserts_:ends_;const auto bit=1u<<(e.ordinal-1);
        const bool fresh=!(mask&bit);mask|=bit;return fresh;
    }
    bool inserted(unsigned n)const{return n&&n<=feedSlots&&(inserts_&(1u<<(n-1)));}
    bool ended(unsigned n)const{return n&&n<=feedSlots&&(ends_&(1u<<(n-1)));}
};
// The runtime uses both dimensions independently; a shell-loading automatic
// must never acquire a pump obligation merely because it loads individual shells.
inline constexpr bool shellLoading(const ShotgunSpec* spec){return spec&&spec->reload==ReloadType::ShellByShell;}
inline constexpr bool automaticAction(const ShotgunSpec* spec){return spec&&spec->action==ActionType::Automatic;}
inline constexpr bool pumpAction(const ShotgunSpec* spec){return spec&&spec->action==ActionType::Pump;}
// Pose eligibility does not authorize a shot or bypass pump/reload readiness.
inline bool pumpHeldAim(bool pump,bool eligible,bool held,int loaded,bool reloading,bool pending,bool needsCycle){
    return pump&&eligible&&held&&loaded>0&&!reloading&&!pending&&!needsCycle;
}
inline bool canFeedAfterPump(const ShotgunSpec* spec,bool reloading,bool cycling,bool pending,bool fault,
                            int loaded,int capacity,int stock){
    return pumpAction(spec)&&shellLoading(spec)&&reloading&&cycling&&!pending&&!fault&&
        validCounts(loaded,capacity,stock)&&loaded<capacity&&stock>loaded;
}
// a pump shotgun reloaded with rounds still loaded keeps
// its chamber state. Pumped before the reload -> insert shells and be ready;
// not pumped (spent/empty chamber) -> insert, then pump. An empty-tube start
// already sets the pump obligation, so it still pumps after insertion.
inline constexpr bool pumpAfterShellLoad(const ShotgunSpec* spec,bool chamberNeedsPump){return pumpAction(spec)&&chamberNeedsPump;}
// the Quick Draw refill readies a pump shotgun. An owed stroke is skipped and the next press
// fires; a stroke already running is left to finish (its completion clears the obligation).
inline constexpr bool quickDrawSkipsPump(const ShotgunSpec* spec,bool needsCycle,bool cycling){return pumpAction(spec)&&needsCycle&&!cycling;}
inline bool feedLimitReached(int loaded,int capacity,int stock){
    return validCounts(loaded,capacity,stock)&&(loaded==capacity||loaded==stock);
}

// The shipped FP/TP crossbow ReloadState -> Ready transition blends for .2s.
// Re-entering the same reload state after the old .1s start delay can retain
// the outgoing shell clip, despite NotifyAnimationGraph returning true.
// Keep phase 0 for the blend and two updates before selecting the pump clip.
// This gates graph re-entry only: it never inserts ammo or completes a pump.
class FeedExit {
    Context owner_{};double elapsed_=0;unsigned updates_=0;bool active_=false;
public:
    static constexpr double settleSeconds=.25;
    void begin(Context context){clear();if(valid(context)){owner_=context;active_=true;}}
    bool active()const{return active_;}
    bool matches(Context context)const{return active_&&valid(context)&&context==owner_;}
    bool advance(Context context,double dt){
        if(!matches(context)||!std::isfinite(dt)||dt<=0)return false;
        elapsed_+=std::min(dt,.25);if(updates_<2)++updates_;
        return elapsed_+1e-9>=settleSeconds&&updates_>=2;
    }
    void clear(){owner_={};elapsed_=0;updates_=0;active_=false;}
};
}
