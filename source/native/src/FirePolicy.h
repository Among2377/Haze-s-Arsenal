#pragma once
#include <cmath>
namespace ufg {
enum class FireMode { automatic, semi, bolt };
// Only a valid semi trigger edge in the final 75ms of cooldown may wait for it.
// The magazine still enforces the full interval; reload/pump are never queued.
inline constexpr double SemiReleaseWindow=.075;
inline bool releaseCadenceAllowed(FireMode mode,bool cycling,double cooldown) {
 return std::isfinite(cooldown)&&cooldown<=(mode==FireMode::semi&&!cycling?SemiReleaseWindow:0.);
}
struct Trigger {
 bool down=false, eligible=false, tap=false, pressDriven=false;
 double tapAge=0;
 void input(bool pressed,bool allowed,bool onPress=false) {
  if(pressed&&!down){pressDriven=onPress;eligible=allowed;tap=onPress&&allowed;tapAge=0;}
  if(!pressed&&down){if(!pressDriven){tap=eligible&&allowed;tapAge=0;}eligible=false;}
  down=pressed;
 }
 void advance(double dt) {
  if(!tap)return;
  if(!std::isfinite(dt)||dt<0){clear();return;}
  tapAge+=dt;
  // Bounded frame slack beyond the input window; never replay a hitch backlog.
  if(tapAge>.125)tap=false;
 }
 bool wants(FireMode mode,bool held,bool ready=true) {
  if(mode==FireMode::automatic){
   if(!ready)return false;
   const bool result=held||(pressDriven&&tap);tap=false;return result;
  }
  if(!ready)return false;
  const bool result=tap;tap=false;return result;
 }
 void clear(){tap=false;eligible=false;tapAge=0;} // Require fresh press after cancel.
};
}
