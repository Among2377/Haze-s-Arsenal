#pragma once
#include <algorithm>
#include <cmath>
namespace ufg {
constexpr bool blockedBullet(bool bullet,bool ranged,bool firearm) {return bullet&&ranged&&!firearm;}
// review L12: what the recovery returns of a burst's recoil move `moved` (radians, one axis)
// after the player's own move `user` on that axis: a counter move (opposite sign) is subtracted, a full one leaves nothing.
constexpr float recoveryRemainder(float moved,float user){
 if(moved*user>=0.f)return moved;
 const float m=moved<0?-moved:moved,u=user<0?-user:user;
 return u>=m?0.f:moved+user;
}
// the signed horizontal kick of one shot (r: uniform in [-1, 1]).
constexpr float horizontalKick(float horizontal,float bias,float r){
 const float b=bias<-1.f?-1.f:bias>1.f?1.f:bias;const float q=r<-1.f?-1.f:r>1.f?1.f:r;
 return horizontal>0.f?horizontal*(b+(1.f-(b<0?-b:b))*q):0.f;
}
enum class RecoilGate {ready,disabled,missingAPI,smoothDisabled,cameraOwned,unsupportedCamera};
// the SmoothCam conditions apply only when SmoothCam.dll is loaded; without it recoil runs on the
// game camera (or CINEMACAM). ownerFree covers SmoothCam owners and other CINEMACAM borrowers.
constexpr RecoilGate recoilGate(bool enabled,bool smoothLoaded,bool api,bool smoothEnabled,bool ownerFree,int camera){
    if(!enabled)return RecoilGate::disabled;
    if(smoothLoaded&&!api)return RecoilGate::missingAPI;
    if(smoothLoaded&&!smoothEnabled)return RecoilGate::smoothDisabled;
    if(!ownerFree)return RecoilGate::cameraOwned;
    if(camera!=0&&camera!=9)return RecoilGate::unsupportedCamera;
    return RecoilGate::ready;
}
// Spread tuning is separate. Only braced, stationary machine guns reduce recoil.
constexpr float stanceRecoilScale(bool machineGun,bool crouched,bool moving){
    return machineGun&&crouched&&!moving?.5f:1.f;
}
struct Recoil {
    float pending=0,heat=0;
    float pendingYaw=0,stepYaw=0;   // horizontal kick still to apply (signed degrees, + = right) and this step's share
    void clear(){pending=heat=pendingYaw=stepYaw=0;}
    void shot(float degrees,float stanceScale=1.f,float yawDegrees=0.f){
        if(!std::isfinite(degrees)||degrees<0||!(stanceScale>0&&stanceScale<=1.f))return;
        // Preserve the old anti-backlog cap for small kicks, but never truncate
        // one deliberate large spreadsheet kick (including heat/MCM scaling).
        const float factor=(1.0f+.5f*heat)*stanceScale;
        const float kick=degrees*factor;
        pending=std::min(std::max(3.0f,degrees*1.5f)*stanceScale,pending+kick);heat=std::min(1.0f,heat+.12f);
        if(std::isfinite(yawDegrees)&&yawDegrees!=0.f){   // the same heat / stance chain and backlog cap, either sign
            const float cap=std::max(3.0f,std::fabs(yawDegrees)*1.5f)*stanceScale;
            pendingYaw=std::clamp(pendingYaw+yawDegrees*factor,-cap,cap);
        }
    }
    bool idle()const{return pending<=0&&pendingYaw==0;}
    float step(float dt,float recovery=1){
        stepYaw=0;
        if(!std::isfinite(dt)||dt<=0)return 0;
        dt=std::min(dt,.1f);heat=std::max(0.0f,heat-dt*.8f*std::clamp(recovery,1.f,2.f));
        const float k=1-std::exp(-dt/0.035f);
        float delta=pending*k;pending-=delta;
        if(pending<.0001f){delta+=pending;pending=0;}
        stepYaw=pendingYaw*k;pendingYaw-=stepYaw;
        if(std::fabs(pendingYaw)<.0001f){stepYaw+=pendingYaw;pendingYaw=0;}
        return delta;
    }
};
}
