#include "CriticalNoticePolicy.h"
#include <cassert>
#include <limits>
#include <iostream>
using namespace haze::marksmanship;
int main(){
    assert(criticalEngineNotice(true,true,20));
    assert(!criticalEngineNotice(false,true,20)); // Non-player or corpse.
    assert(!criticalEngineNotice(true,false,20));
    assert(!criticalEngineNotice(true,true,0));
    assert(!criticalEngineNotice(true,true,-1));
    assert(!criticalEngineNotice(true,true,std::numeric_limits<float>::quiet_NaN()));
    assert(criticalCustomNotice(8,true));
    assert(!criticalCustomNotice(8,false)); // Roll alone or cancelled queued damage.
    assert(!criticalCustomNotice(0,true));
    assert(!criticalCustomNotice(std::numeric_limits<float>::infinity(),true));
    auto receipt=std::make_shared<CriticalNoticeReceipt>();
    unsigned notices=0;
    if(criticalEngineNotice(true,true,20)&&claimCriticalNotice(receipt))++notices;
    if(criticalCustomNotice(8,true)&&claimCriticalNotice(receipt))++notices;
    assert(notices==1);
    auto reversed=std::make_shared<CriticalNoticeReceipt>();notices=0;
    if(criticalCustomNotice(8,true)&&claimCriticalNotice(reversed))++notices;
    if(criticalEngineNotice(true,true,20)&&claimCriticalNotice(reversed))++notices;
    assert(notices==1);
    auto nativeZero=std::make_shared<CriticalNoticeReceipt>();notices=0;
    if(criticalEngineNotice(true,true,0)&&claimCriticalNotice(nativeZero))++notices;
    if(criticalCustomNotice(8,true)&&claimCriticalNotice(nativeZero))++notices;
    assert(notices==1); // Suppressed base damage must not hide applied critical extra damage.
    assert(criticalCustomNotice(8,true)&&claimCriticalNotice({})); // Custom-only, no receipt needed.
    // The presentation/toggles now belong to CombatNotices rather than the
    // optional perk CenterNotices queue. Preserve hit success/dedup policy here.
    std::cout<<"PASS: critical damage gating; native/custom per-hit receipt in both orders; zero-native custom fallback; invalid/zero damage rejection. UI/toggles tested separately."<<std::endl;
}
