#pragma once
#include <algorithm>
#include "Variants.h"
#include "GunTraits.h"
struct ReloadTiming {double length,sound,attach=.666667;};
inline ReloadTiming reloadTiming(unsigned index,bool /*first*/,bool sneaking) {
    // both views use the authored third-person action duration,
    // sound and attachment times for the current posture. The FP HKX overlay
    // retimes its original poses and event timestamps to the matching TP clip.
    // firstLength/reloadFirst remain source references, never a second gameplay
    // timing setting. Runtime edits to thirdLength/reloadThird affect both views.
    const auto& t=hazeGun::traits[index];
    const auto& o=sneaking&&t.reloadThirdSneak.length>0?t.reloadThirdSneak:t.reloadThird;
    if(o.length>0)return {o.length,o.sound,o.attach};
    const auto& v=variants[index];return {v.thirdLength,v.thirdSound};
}
inline ReloadTiming cycleTiming(bool /*first*/,bool sneak,unsigned index=variants.size()) {
    // One cadence for FP/TP, preserving every per-weapon TP override.
    if(index<variants.size()){
        const auto& t=hazeGun::traits[index];
        const auto& o=sneak&&t.cycleThirdSneak.length>0?t.cycleThirdSneak:t.cycleThird;
        if(o.length>0)return {o.length,o.sound,o.attach};
    }
    return sneak?ReloadTiming{2.8,2.0}:ReloadTiming{2.4,1.6};
}
// F01: the retry waits for the attachment time. A posture without an authored one (a pack TIME line with
// attach 0, a look / insert time without one) uses half the clip, never under the default - not .9 s before arrowAttach.
inline double retryAttachAt(double attach,double length) {
    if(attach>0)return attach;
    return std::max(.666667,length>0?.5*length:0.);
}
inline bool needsSneakRetry(unsigned index,bool pending,bool sneak,bool retried,bool attached,double elapsed,double attachAt=.666667) {
    return index<variants.size()&&!pending&&sneak&&!retried&&!attached&&elapsed>=std::max(.9,attachAt+.2);
}
