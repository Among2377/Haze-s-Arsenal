#pragma once
#include <cmath>
namespace haze::marksmanship {
// Haze's primary hold is the existing crossbow aim gesture (release fires a
// bolt rifle). Blocking is an off-hand/bash graph state, not this gesture.
constexpr bool sniperAimEligible(bool primaryHeld,bool drawn,bool busy,bool interrupted){
    return primaryHeld&&drawn&&!busy&&!interrupted;
}
struct WidowmakerWindow {
    double since=0,expires=0;
    bool charging=false;
    bool active(double now) const {return std::isfinite(now)&&now<expires;}
    void interrupt(){charging=false;}
    void clear(){*this={};}
    bool update(double now,bool aiming){
        if(!std::isfinite(now)){interrupt();return false;}
        if(!aiming){since=now;interrupt();return false;}
        if(!charging)since=now;
        charging=true;
        if(now-since<3||active(now))return false;
        expires=now+4;since=expires;return true;
    }
};
}
