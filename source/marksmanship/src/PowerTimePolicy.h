#pragma once
#include "PowerPolicy.h"
namespace haze::marksmanship {
constexpr float powerTimeScale(Power power,unsigned rank){
    return power==Power::deadEye?(rank==2?.1f:.2f):power==Power::curtainCall?.4f:1.f;
}
// Preserve the most recent engine request (including zoom ending mid-power).
// Power scales are absolute, never multiplied by Eagle Eye / Argos Eye.
class PowerTimePolicy {
    float background=1,overrideScale=1,aimScale=1;
public:
    bool active()const{return overrideScale<1||aimScale<1;}
    float requested()const{return background;}
    float scale()const{return overrideScale<1?overrideScale:aimScale<1?background*aimScale:background;}
    float powerScale()const{return overrideScale;}
    float aimingScale()const{return aimScale;}
    float external(float value){
        if(!std::isfinite(value)||value<=0)return value;
        background=value;
        return active()?scale():value;
    }
    float change(Power power,unsigned rank,float currentTarget){
        if(!active()&&std::isfinite(currentTarget)&&currentTarget>0)background=currentTarget;
        overrideScale=powerTimeScale(power,rank);
        return scale();
    }
    float aim(float value,float currentTarget){
        if(!active()&&std::isfinite(currentTarget)&&currentTarget>0)background=currentTarget;
        aimScale=std::isfinite(value)?std::clamp(value,.01f,1.f):1.f;
        return scale();
    }
};
inline float unpausedRealDelta(float realDelta){
    return std::isfinite(realDelta)?std::max(realDelta,0.f):0.f;
}
}
