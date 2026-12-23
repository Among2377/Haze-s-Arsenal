#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
namespace ufg {
// Main-thread diagnostics. Fixed memory, no per-shot log or allocation.
struct FireTimingWindow {
    struct Sample {double intervalMs=0,targetMs=0,authorizeMs=0,completeMs=0,launchWaitMs=0,returnWaitMs=0;bool immediate=false;};
    struct Summary {unsigned count=0,immediate=0;double intervalMs=0,targetMs=0,authorizeMs=0,completeMs=0,maxIntervalMs=0,launchWaitMs=0,returnWaitMs=0;Sample slowest;};
    std::array<Sample,64> samples{};
    unsigned count=0,next=0;std::uint32_t weapon=0;
    double lastLaunch=0;
    void breakSeries(){lastLaunch=0;}
    void record(std::uint32_t w,double launch,double targetMs,double authorizeMs,double completeMs,double launchWaitMs=0,double returnWaitMs=0,bool immediate=false){
        if(!w||!std::isfinite(launch)||launch<=0||!std::isfinite(targetMs)||targetMs<=0||
           !std::isfinite(authorizeMs)||authorizeMs<0||!std::isfinite(completeMs)||completeMs<0||
           !std::isfinite(launchWaitMs)||launchWaitMs<0||!std::isfinite(returnWaitMs)||returnWaitMs<0){breakSeries();return;}
        if(weapon!=w){weapon=w;count=next=0;breakSeries();}
        if(lastLaunch>0&&launch>lastLaunch){
            samples[next]={(launch-lastLaunch)*1000,targetMs,authorizeMs,completeMs,launchWaitMs,returnWaitMs,immediate};
            next=(next+1)%samples.size();count=std::min(count+1,static_cast<unsigned>(samples.size()));
        }
        lastLaunch=launch;
    }
    Summary summary() const {
        Summary s;s.count=count;
        for(unsigned i=0;i<count;++i){const auto& v=samples[i];s.intervalMs+=v.intervalMs;s.targetMs+=v.targetMs;
            s.authorizeMs+=v.authorizeMs;s.completeMs+=v.completeMs;s.launchWaitMs+=v.launchWaitMs;s.returnWaitMs+=v.returnWaitMs;
            s.immediate+=v.immediate?1:0;
            if(v.intervalMs>s.maxIntervalMs){s.maxIntervalMs=v.intervalMs;s.slowest=v;}}
        if(count){s.intervalMs/=count;s.targetMs/=count;s.authorizeMs/=count;s.completeMs/=count;s.launchWaitMs/=count;s.returnWaitMs/=count;}
        return s;
    }
};
}
