#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
namespace ufg {
inline int actionProgress(bool busy,bool queued,double elapsed,double length){
    if(!busy||queued||!std::isfinite(elapsed)||!std::isfinite(length)||length<=0)return 0;
    return static_cast<int>(std::clamp(elapsed/length,0.0,.99)*1000);
}
// Only committed ammunition changes this value. Queuing/animation time cannot
// grant visual progress. Full magazines may display 100%, unlike timed actions.
inline int shellReloadProgress(int loaded,int capacity){
    if(capacity<=0)return 0;
    return static_cast<int>(1000LL*std::clamp(loaded,0,capacity)/capacity);
}
inline bool currentCompletion(std::uint64_t expectedSession,std::uint64_t currentSession,std::uint32_t token,std::uint32_t pending){
    return expectedSession==currentSession&&token!=0&&token==pending;
}
}
