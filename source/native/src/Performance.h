#pragma once
#include "DiagLog.h"
#include "FireTiming.h"
#include <atomic>
#include <chrono>
#include <cstdint>

namespace hazePerf {
// Bounded counters only. Detailed shot logging is opt-in, never an unbounded queue.
inline std::atomic_bool verbose=false;
inline std::atomic_uint64_t repairs=0,damageEvents=0,iedScans=0,bleedEvents=0,npcShots=0;
inline bool sample(std::atomic_uint64_t& counter){
    auto n=counter.fetch_add(1,std::memory_order_relaxed)+1;
    return verbose.load(std::memory_order_relaxed)||n<=4||n%256==0;
}
struct Metric {
    std::uint64_t count=0;
    double total=0,maximum=0;
    void add(double value){++count;total+=value;maximum=std::max(maximum,value);}
    double average()const{return count?total/count:0;}
};
inline Metric updates,authorizeWait,fireWait;
// (1.0): main-thread only. hookShare = the update hook without the engine's own update; visualShare = its visual part
// (engineUs / visualUs of the running update); favoritePass = the 4 Hz back-display pass; rankPass = the 1 Hz perk check.
inline Metric hookShare,visualShare,favoritePass,rankPass;
inline double engineUs=0;
inline double microsSince(std::chrono::steady_clock::time_point t){return std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-t).count();}
struct PhaseSample{Metric& metric;std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();~PhaseSample(){metric.add(microsSince(start));}};
inline void logPhases(){
    HAZE_DIAG_INFO("Haze phases: own share of the update avgUs={:.1f} maxUs={:.1f} n={}; visual avgUs={:.1f} maxUs={:.1f}; locked avgUs={:.1f} maxUs={:.1f}; favourite pass avgUs={:.1f} maxUs={:.1f} n={}; perk check avgUs={:.1f} maxUs={:.1f} n={}",
        hookShare.average(),hookShare.maximum,hookShare.count,visualShare.average(),visualShare.maximum,updates.average(),updates.maximum,
        favoritePass.average(),favoritePass.maximum,favoritePass.count,rankPass.average(),rankPass.maximum,rankPass.count);
}
inline ufg::FireTimingWindow fireTiming;
inline std::uint64_t lateCompletions=0;
inline std::atomic_uint64_t actorScans=0,actorVisits=0,actorHostility=0,actorDistance=0;
inline Metric frameIntervals;
inline std::chrono::steady_clock::time_point authorizedAt;

// Sample the first 24 Haze weapon equip events and the next three updates.
// All observations are main-thread only. The timers outlive the caller's lock.
using EquipClock=std::chrono::steady_clock;
inline unsigned equipTraceId=0,equipTraceFrames=0;
inline unsigned armEquipTrace(){
    if(equipTraceId>=24)return 0;
    equipTraceFrames=3;
    return ++equipTraceId;
}
inline EquipClock::time_point equipTraceNow(unsigned trace){
    return trace?EquipClock::now():EquipClock::time_point{};
}
inline double equipTraceMs(EquipClock::time_point start){
    return start==EquipClock::time_point{}?0.0:std::chrono::duration<double,std::milli>(EquipClock::now()-start).count();
}
struct EquipTaskSample {
    unsigned id,form;
    bool equipped;
    EquipClock::time_point start;
    double queueMs,lockMs=0,refreshMs=0;
    EquipTaskSample(unsigned trace,unsigned object,bool worn,EquipClock::time_point queued):
        id(trace),form(object),equipped(worn),start(equipTraceNow(trace)),queueMs(equipTraceMs(queued)){}
    ~EquipTaskSample(){
        if(id)HAZE_DIAG_INFO("Haze equip trace={} task base={:08X} equipped={} queueMs={:.2f} lockMs={:.2f} refreshMs={:.2f} totalMs={:.2f}",
            id,form,equipped,queueMs,lockMs,refreshMs,equipTraceMs(start));
    }
};
struct EquipFrameSample {
    unsigned id=equipTraceFrames?equipTraceId:0;
    unsigned frame=0,fromForm=0,toForm=0,fromOwner=0,toOwner=0;
    EquipClock::time_point start=equipTraceNow(id);
    double engineMs=0,visualMs=0,lockMs=0,iedMs=0,speedMs=0,syncMs=0,ammoMs=0;
    double loadMs=0,finishMs=0;unsigned loads=0;   // inside visualMs - cache-miss NIF loads, FO4 finish swaps
    float dt=0;
    explicit EquipFrameSample(float seconds):dt(seconds){
        if(id)frame=4-equipTraceFrames--;
    }
    ~EquipFrameSample(){
        if(id)HAZE_DIAG_INFO("Haze equip trace={} frame={} from={:08X}/{} to={:08X}/{} dtMs={:.2f} totalMs={:.2f} engineMs={:.2f} visualMs={:.2f} lockMs={:.2f} iedMs={:.2f} speedMs={:.2f} syncMs={:.2f} ammoMs={:.2f} loadMs={:.2f} loads={} finishMs={:.2f}",
            id,frame,fromForm,fromOwner,toForm,toOwner,dt*1000.f,equipTraceMs(start),engineMs,visualMs,lockMs,iedMs,speedMs,syncMs,ammoMs,loadMs,loads,finishMs);
    }
};
// where one slow update spent its time. The visual marks are cumulative from the start of the visual part
// (IED, then weapon visuals + favourite looks, then aim lock / part motion, then the magazine, then casings).
struct FrameSplit{double iedUs=0,looksUs=0,partUs=0,magazineUs=0,casingUs=0,visualUs=0,lockedUs=0,preEngineUs=0,lockWaitUs=0;
    double pre[8]{};};   // P7: cumulative marks before the engine call (see Update.inl)   // P6: before the engine call / waiting for the lock
inline FrameSplit frame;
inline unsigned slowFrameLogs=0;   // per session (revert resets it)
inline constexpr double slowFrameUs=10000;
inline void slowFrame(double ownUs,unsigned loads,double loadMs,double finishMs){
    if(!hazeDiagOn())return;   // test builds only
    if(ownUs<slowFrameUs||slowFrameLogs>=12)return;
    ++slowFrameLogs;
    HAZE_DIAG_INFO("Haze slow update ownMs={:.2f} engineMs={:.2f}; visual (cumulative ms) IED={:.2f} looks={:.2f} parts={:.2f} magazine={:.2f} casings={:.2f} total={:.2f}; locked tick={:.2f}; before engine={:.2f}; lock wait={:.2f}; NIF loads={} loadMs={:.2f} finishMs={:.2f}",
        ownUs/1000,engineUs/1000,frame.iedUs/1000,frame.looksUs/1000,frame.partUs/1000,frame.magazineUs/1000,frame.casingUs/1000,frame.visualUs/1000,frame.lockedUs/1000,frame.preEngineUs/1000,frame.lockWaitUs/1000,loads,loadMs,finishMs);
    // P7 (user test 23:41:22: the mod window opened in 1.3 ms, yet 29.3 ms passed before the engine call): cumulative ms
    HAZE_DIAG_INFO("Haze slow update before engine (cumulative ms): start={:.2f} window={:.2f} status={:.2f} state={:.2f} enforce={:.2f} fireReady={:.2f} spine={:.2f} restore={:.2f}",
        frame.pre[0]/1000,frame.pre[1]/1000,frame.pre[2]/1000,frame.pre[3]/1000,frame.pre[4]/1000,frame.pre[5]/1000,frame.pre[6]/1000,frame.pre[7]/1000);
}
struct UpdateSample {
    std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
    ~UpdateSample(){frame.lockedUs=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();updates.add(frame.lockedUs);}
};
inline void flushOccasionally(){
    static auto next=std::chrono::steady_clock::time_point{};
    auto now=std::chrono::steady_clock::now();
    if(now>=next){next=now+std::chrono::seconds(5);spdlog::default_logger()->flush();}
    if(hazeDiagOn()){static auto phases=now+std::chrono::seconds(60);if(now>=phases){phases=now+std::chrono::seconds(60);logPhases();}}
}
inline void report(){
    logPhases();
    const auto recent=fireTiming.summary();
    SKSE::log::info("Haze recent automatic fire: weapon={:08X} intervals={} actualRPM={:.1f} targetRPM={:.1f} intervalMs={:.2f} maxMs={:.2f} authorizeMs={:.2f} completeMs={:.2f}; completions caught before fire decision={}",
        fireTiming.weapon,recent.count,recent.intervalMs>0?60000/recent.intervalMs:0,recent.targetMs>0?60000/recent.targetMs:0,
        recent.intervalMs,recent.maxIntervalMs,recent.authorizeMs,recent.completeMs,lateCompletions);
    SKSE::log::info("Haze shot stages: intervals={} immediate={} Papyrus={} authorizeToLaunchAvgMs={:.2f} launchToFinishAvgMs={:.2f}; slowest intervalMs={:.2f} targetMs={:.2f} authorizeMs={:.2f} authorizeToLaunchMs={:.2f} launchToFinishMs={:.2f} immediate={}",
        recent.count,recent.immediate,recent.count-recent.immediate,recent.launchWaitMs,recent.returnWaitMs,
        recent.slowest.intervalMs,recent.slowest.targetMs,recent.slowest.authorizeMs,recent.slowest.launchWaitMs,recent.slowest.returnWaitMs,recent.slowest.immediate);
    SKSE::log::info("Haze actor queries: scans={} visits={} hostilityChecks={} distanceChecks={}; active player-update dt avgMs={:.2f} maxMs={:.2f}",
        actorScans.load(),actorVisits.load(),actorHostility.load(),actorDistance.load(),frameIntervals.average(),frameIntervals.maximum);
    SKSE::log::info("Haze performance: update count={} avgUs={:.2f} maxUs={:.2f}; authorize wait avgMs={:.2f} maxMs={:.2f}; fire completion avgMs={:.2f} maxMs={:.2f}; repaired={} hitDiagnostics={} IED scans={} verbose={}",
        updates.count,updates.average(),updates.maximum,authorizeWait.average(),authorizeWait.maximum,
        fireWait.average(),fireWait.maximum,repairs.load(),damageEvents.load(),iedScans.load(),verbose.load());
    spdlog::default_logger()->flush();
}
}
