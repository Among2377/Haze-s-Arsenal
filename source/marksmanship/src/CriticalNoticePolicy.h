#pragma once
#include <atomic>
#include <cmath>
#include <memory>

namespace haze::marksmanship {
// Power notices occupy 172..174 and generic temporary messages use 175.
inline constexpr unsigned criticalNoticeId=176;
struct CriticalNoticeReceipt {
    std::atomic_bool announced=false;
    bool claim(){return !announced.exchange(true,std::memory_order_relaxed);}
};
using CriticalNoticeReceiptPtr=std::shared_ptr<CriticalNoticeReceipt>;
inline bool claimCriticalNotice(const CriticalNoticeReceiptPtr& receipt){
    return !receipt||receipt->claim();
}
inline bool criticalEngineNotice(bool eligiblePlayerHit,bool engineCritical,float finalizedDamage){
    return eligiblePlayerHit&&engineCritical&&std::isfinite(finalizedDamage)&&finalizedDamage>0;
}
inline bool criticalCustomNotice(float criticalContribution,bool damageCallExecuted){
    return damageCallExecuted&&std::isfinite(criticalContribution)&&criticalContribution>0;
}
}
