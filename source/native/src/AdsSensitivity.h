#pragma once
// the look input of Haze ADS times the MCM multiplier of the current aim.
// LookHandler mouse / thumbstick handlers are chained: the event is scaled for the original call and restored after it.
#include "AdsPolicy.h"
#include "DiagLog.h"
#include <atomic>
namespace hazeADS::sensitivity {
inline std::atomic<float> scale=1.f;   // main thread: written by applyAdsCamera, read by the input handlers
inline MouseCarry carry;
using MouseFn=void(*)(RE::PlayerInputHandler*,RE::MouseMoveEvent*,RE::PlayerControlsData*);
using StickFn=void(*)(RE::PlayerInputHandler*,RE::ThumbstickEvent*,RE::PlayerControlsData*);
inline REL::Relocation<MouseFn> originalMouse;
inline REL::Relocation<StickFn> originalStick;
inline bool installed=false;
inline float current(){const float s=scale.load(std::memory_order_relaxed);return aimedWeapon.load(std::memory_order_acquire)&&std::isfinite(s)&&s>0.f?s:1.f;}
inline std::atomic<float> vertical=1.f;   // MCM vertical ratio / engine ratio (written by readAdsSensitivity), always applied
inline float verticalNow(){const float v=vertical.load(std::memory_order_relaxed);return std::isfinite(v)&&v>0.f?v:1.f;}
// test builds: the look gain the engine gives per mouse count (lookInputVec after the original call minus before), yaw and pitch
// apart, small (|count| <= 2) and large (|count| >= 10) yaw moves apart (mouse acceleration). One line per 30 s with input.
struct GainProbe{double inX=0,outX=0,inY=0,outY=0,absX=0,absY=0,smallIn=0,smallOut=0,bigIn=0,bigOut=0;unsigned events=0,lines=0;std::uint64_t last=0;};
inline GainProbe probe;
inline void measure(const RE::PlayerControlsData* d,RE::NiPoint2 before,std::int32_t x,std::int32_t y){
 if(!d)return;const float ox=std::fabs(d->lookInputVec.x-before.x),oy=std::fabs(d->lookInputVec.y-before.y);
 auto& g=probe;++g.events;
 if(x){g.inX+=std::abs(x);g.outX+=ox;g.absX+=std::fabs(d->lookInputVec.x);if(std::abs(x)<=2){g.smallIn+=std::abs(x);g.smallOut+=ox;}else if(std::abs(x)>=10){g.bigIn+=std::abs(x);g.bigOut+=ox;}}
 if(y){g.inY+=std::abs(y);g.outY+=oy;g.absY+=std::fabs(d->lookInputVec.y);}
 const auto now=GetTickCount64();if(!g.last)g.last=now;
 if(now-g.last<30000||g.lines>=40||g.inX<50||g.inY<50)return;
 const double gx=g.outX/g.inX,gy=g.outY/g.inY;
 HAZE_DIAG_INFO("Haze look gain (test): events={} yaw/count={:.6f} pitch/count={:.6f} pitch:yaw={:.3f} (vector after the call: {:.3f}) (counts after Haze scaling); yaw small moves {:.6f} large moves {:.6f} (n {:.0f}/{:.0f}; differ = mouse acceleration)",
  g.events,gx,gy,gx>0?gy/gx:0.,g.absX>0?(g.absY/g.inY)/(g.absX/g.inX):0.,g.smallIn>0?g.smallOut/g.smallIn:0.,g.bigIn>0?g.bigOut/g.bigIn:0.,g.smallIn,g.bigIn);
 const unsigned lines=g.lines+1;g={};g.lines=lines;g.last=now;
}
inline void mouse(RE::PlayerInputHandler* self,RE::MouseMoveEvent* e,RE::PlayerControlsData* d){
 const float s=current(),v=verticalNow();
 if(!e||(s==1.f&&v==1.f)){carry.reset();
  if(hazeDiagOn()){const auto before=d?d->lookInputVec:RE::NiPoint2{};originalMouse(self,e,d);if(e)measure(d,before,e->mouseInputX,e->mouseInputY);return;}
  originalMouse(self,e,d);return;}
 const auto x=e->mouseInputX,y=e->mouseInputY;const auto o=carry.scale(x,y,s,s*v);
 e->mouseInputX=o[0];e->mouseInputY=o[1];
 const auto before=d?d->lookInputVec:RE::NiPoint2{};
 originalMouse(self,e,d);
 if(hazeDiagOn())measure(d,before,o[0],o[1]);
 e->mouseInputX=x;e->mouseInputY=y;
}
inline void stick(RE::PlayerInputHandler* self,RE::ThumbstickEvent* e,RE::PlayerControlsData* d){
 const float s=current(),v=verticalNow();
 if(!e||(s==1.f&&v==1.f)){originalStick(self,e,d);return;}
 const float x=e->xValue,y=e->yValue;e->xValue=x*s;e->yValue=y*s*v;originalStick(self,e,d);e->xValue=x;e->yValue=y;
}
inline void install(){
 if(installed)return;
 REL::Relocation<std::uintptr_t> look{RE::VTABLE_LookHandler[0]};
 originalMouse=look.write_vfunc(hazeRuntime::slot::lookMouse,mouse);
 originalStick=look.write_vfunc(hazeRuntime::slot::lookStick,stick);
 installed=true;SKSE::log::info("Haze ADS sensitivity installed: LookHandler mouse + thumbstick, original chains retained");
}
}
