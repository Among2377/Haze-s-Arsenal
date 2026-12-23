#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <istream>
#include <string>
#include "../../smoothcam/src/ReticlePolicy.h"

namespace hazeADS {
enum class Mode { hold, toggle };
// One transient equip session, never serialized into a save. No native attack
// state is used to represent ADS: pose, spread and future perks share this state.
struct State {
    bool active=false, down=false;
    std::uint32_t weapon=0;
    double idle=0;
    // Counts ADS exits caused by the player's own input (hold release, toggle
    // press). cancel()/advance() exits (stamina, timeout, eligibility) do not
    // count. Read by Dead Eye's ADS charge.
    unsigned userExits=0;
    void cancel(){active=false;weapon=0;idle=0;} // keep down: require a fresh press
    void reset(){cancel();down=false;}
    void edge(bool pressed,Mode mode,bool eligible,std::uint32_t current){
        if(!pressed){down=false;if(mode==Mode::hold){if(active)++userExits;cancel();}return;}
        if(down)return;
        down=true;
        if(!eligible){cancel();return;}
        if(mode==Mode::toggle&&active){++userExits;cancel();return;}
        active=true;weapon=current;idle=0;
    }
    void advance(double dt,Mode mode,double timeout,bool eligible,std::uint32_t current){
        if(!active)return;
        if(!eligible||current!=weapon){cancel();return;}
        if(std::isfinite(dt)&&dt>0)idle+=dt;
        if(mode==Mode::toggle&&idle>=timeout)cancel();
    }
    void shot(std::uint32_t current){if(active&&weapon==current)idle=0;}
};
// A completed automatic bolt/pump can restore intent, but an interruption,
// empty stamina, release in hold mode or changed weapon cannot resurrect ADS.
struct CycleReturn {
    std::uint32_t weapon=0;
    void clear(){weapon=0;}
    bool advance(Mode mode,bool down,bool context,std::uint32_t current,bool busy){
        if(!weapon)return false;
        if(!context||weapon!=current||(mode==Mode::hold&&!down)){clear();return false;}
        if(busy)return false;
        clear();return true;
    }
};
// (MCM [ShoulderAds] bEnabled, default off). Third person only.
// A press starts the shoulder aim (third-person ADS) as soon as ordinary eligibility holds (no decision
// delay). Released within tapSeconds of the press = tap: that aim becomes the ADS (first person, or the scope overlay of a
// scope gun; switched = the view may change now) which a later press ends (toggle). Still held = it stays the shoulder
// aim while held (hold); a scope gun shows no overlay and zooms a fixed shoulderZoom. A press not yet eligible waits
// (pending); a tap released while waiting gets at most tapGrace (not spent during a DRAWSETTLE draw).
struct ShoulderMix {
    enum class Kind { none, pending, first, shoulder };
    static constexpr double tapSeconds=.25, tapGrace=.5;
    static constexpr float shoulderZoom=2.f;
    Kind kind=Kind::none;
    bool released=false, provisional=false, switched=false;   // provisional: a shoulder aim still inside the tap window
    double held=0;
    std::uint32_t weapon=0;
    void clear(){kind=Kind::none;released=false;provisional=false;switched=false;held=0;weapon=0;}
    bool pending() const{return kind==Kind::pending;}
    void press(std::uint32_t current){clear();kind=Kind::pending;weapon=current;}
    void release(){
        if(kind==Kind::shoulder&&provisional){kind=Kind::first;provisional=false;switched=true;return;}   // tap: shoulder -> ADS
        if(kind!=Kind::pending||released)return;
        if(held>=tapSeconds){clear();return;}                // a hold that never became eligible starts nothing
        released=true;held=0;
    }
    // The kind ADS starts as in this update, or none.
    // waitingDraw: a DRAWSETTLE draw is still owed - a tap waits for it without spending its grace.
    Kind advance(double dt,bool context,bool eligible,std::uint32_t current,bool waitingDraw=false){
        const double step=std::isfinite(dt)&&dt>0?std::min(dt,.25):0.;
        if(kind==Kind::shoulder&&provisional){
            held+=step;
            if(held>=tapSeconds||!context||current!=weapon)provisional=false;   // a hold from now on
            return Kind::none;
        }
        if(kind!=Kind::pending)return Kind::none;
        if(!context||current!=weapon){clear();return Kind::none;}
        if(released){
            if(eligible){kind=Kind::first;return kind;}
            if(!waitingDraw)held+=step;
            if(held>=tapGrace)clear();
            return Kind::none;
        }
        if(eligible){kind=Kind::shoulder;provisional=held<tapSeconds;return kind;}
        held+=step;
        return Kind::none;
    }
    Mode mode(Mode base) const{
        if(kind==Kind::first)return Mode::toggle;
        if(kind==Kind::shoulder||kind==Kind::pending)return Mode::hold;
        return base;
    }
};
// <section> <key>=<number> (MCM Helper ModSettingFloat / Int); a finite value inside [lo, hi] replaces `current`.
inline float sectionNumber(std::istream& in,std::string_view sectionName,std::string_view keyName,float current,float lo,float hi){
    std::string line;bool section=false;
    while(std::getline(in,line)){
        if(line.rfind("\xEF\xBB\xBF",0)==0)line.erase(0,3);
        while(!line.empty()&&(line.back()=='\r'||line.back()==' '||line.back()=='\t'))line.pop_back();
        const auto start=line.find_first_not_of(" \t");if(start==std::string::npos)continue;
        line.erase(0,start);
        if(line.front()==';'||line.front()=='#')continue;
        if(line.front()=='['){section=line==sectionName;continue;}
        if(!section)continue;
        const auto eq=line.find('=');if(eq==std::string::npos)continue;
        auto key=line.substr(0,eq);while(!key.empty()&&(key.back()==' '||key.back()=='\t'))key.pop_back();
        if(key!=keyName)continue;
        const auto text=line.substr(eq+1);char* end=nullptr;const float v=std::strtof(text.c_str(),&end);if(end!=text.c_str()&&std::isfinite(v)&&v>=lo&&v<=hi)current=v;   // no exceptions (C4530 builds)
    }
    return current;
}
// <section> <key>=0|1 (MCM Helper ModSettingBool); later files override earlier ones, other values keep `current`.
inline bool sectionFlag(std::istream& in,std::string_view sectionName,std::string_view keyName,bool current){
    std::string line;bool section=false;
    while(std::getline(in,line)){
        if(line.rfind("\xEF\xBB\xBF",0)==0)line.erase(0,3);
        while(!line.empty()&&(line.back()=='\r'||line.back()==' '||line.back()=='\t'))line.pop_back();
        const auto start=line.find_first_not_of(" \t");if(start==std::string::npos)continue;
        line.erase(0,start);
        if(line.front()==';'||line.front()=='#')continue;
        if(line.front()=='['){section=line==sectionName;continue;}
        if(!section)continue;
        const auto eq=line.find('=');if(eq==std::string::npos)continue;
        auto key=line.substr(0,eq);while(!key.empty()&&(key.back()==' '||key.back()=='\t'))key.pop_back();
        auto value=line.substr(eq+1);value.erase(0,std::min(value.size(),value.find_first_not_of(" \t")));
        if(key==keyName&&(value=="0"||value=="1"))current=value=="1";
    }
    return current;
}
// [ShoulderAds] bEnabled=0|1 (MCM Helper ModSettingBool). Later files override earlier ones; other values keep `current`.
inline bool shoulderMixSetting(std::istream& in,bool current){
    std::string line;bool section=false;
    while(std::getline(in,line)){
        if(line.rfind("\xEF\xBB\xBF",0)==0)line.erase(0,3);
        while(!line.empty()&&(line.back()=='\r'||line.back()==' '||line.back()=='\t'))line.pop_back();
        const auto start=line.find_first_not_of(" \t");if(start==std::string::npos)continue;
        line.erase(0,start);
        if(line.front()==';'||line.front()=='#')continue;
        if(line.front()=='['){section=line=="[ShoulderAds]";continue;}
        if(!section)continue;
        const auto eq=line.find('=');if(eq==std::string::npos)continue;
        auto key=line.substr(0,eq);while(!key.empty()&&(key.back()==' '||key.back()=='\t'))key.pop_back();
        auto value=line.substr(eq+1);value.erase(0,std::min(value.size(),value.find_first_not_of(" \t")));
        if(key=="bEnabled"&&(value=="0"||value=="1"))current=value=="1";
    }
    return current;
}
// MCM [AdsSensitivity] look multipliers - third-person shoulder aim / first-person ADS
// (the scope overlay counts as first person), each below / from 4x magnification. Out of range = clamped, not finite = 1.
struct Sensitivity {
    float thirdNormal=1.f,thirdHigh=1.f,firstNormal=1.f,firstHigh=1.f;
    static float clean(float v){return std::isfinite(v)?std::clamp(v,.05f,2.f):1.f;}
    float pick(bool third,float zoom)const{const bool high=std::isfinite(zoom)&&zoom>=4.f;return clean(third?(high?thirdHigh:thirdNormal):(high?firstHigh:firstNormal));}
};
// (peer request, user approved): MCM [Look] fVerticalRatio = final vertical / horizontal turn speed (0.5..2.0, 1 = the same
// speed as most shooters). The engine's own ratio (Skyrim.ini fMouseHeadingYScale, 0.85 by default - checked in test builds by the
// measured look gain) is divided out: the vertical look input is multiplied by wanted / engine, always (aimed or not).
inline float verticalWanted(float v){return std::isfinite(v)&&v>0.f?std::clamp(v,.5f,2.f):1.f;}
inline float verticalCorrection(float wanted,float engine){
    if(!std::isfinite(engine)||engine<=0.f)engine=1.f;
    const float c=verticalWanted(wanted)/engine;return std::isfinite(c)?std::clamp(c,.25f,4.f):1.f;
}
// Integer mouse deltas scaled with the remainder carried to the next event (slow moves at x0.1 still turn the view).
struct MouseCarry {
    float x=0.f,y=0.f;
    void reset(){x=y=0.f;}
    std::array<std::int32_t,2> scale(std::int32_t dx,std::int32_t dy,float s){return scale(dx,dy,s,s);}
    std::array<std::int32_t,2> scale(std::int32_t dx,std::int32_t dy,float sx,float sy){   // own vertical factor
        const float fx=static_cast<float>(dx)*sx+x,fy=static_cast<float>(dy)*sy+y;
        const auto ox=static_cast<std::int32_t>(std::lround(fx)),oy=static_cast<std::int32_t>(std::lround(fy));
        x=fx-static_cast<float>(ox);y=fy-static_cast<float>(oy);return {ox,oy};
    }
};
inline float staminaUse(float seconds,float perSecond,float available){
    if(!std::isfinite(seconds)||!std::isfinite(perSecond)||!std::isfinite(available)||seconds<=0||perSecond<=0||available<=0)return 0;
    return std::min(available,seconds*perSecond);
}
constexpr bool supported(unsigned caliber){return caliber<6;} // All six registered Haze classes; player/3P gating is separate.
// Eagle Eye / Argos Eye no longer add magnification in
// third-person ADS (the ADS profile already zooms); they only slow time.
constexpr float zoomPerkBonus(unsigned,unsigned){return 0.f;}
inline float totalZoom(float base,float bonus){return std::clamp(base+bonus,1.f,20.f);}
constexpr float aimTimeScale(unsigned caliber,unsigned rank){
    if(caliber==3)return rank>=2?.6f:rank==1?.8f:1.f;                       // Eagle Eye 20/40%
    if(caliber==4)return rank>=3?.25f:rank==2?.5f:rank==1?.75f:1.f;          // Argos Eye 25/50/75%
    return 1.f;
}
template<class T> T tune(T value,bool aimed){
    if(aimed){value.spread*=.7f;value.maximum*=.7f;}
    return value;
}
inline float zoomFov(float degrees,float factor=1.25f){
    constexpr float rad=.0174532925199433f;
    return 2.f*std::atan(std::tan(degrees*rad*.5f)/factor)/rad;
}
// Restore only the value we still own. If another camera mod changes the FOV,
// yield for this gesture instead of repeatedly applying a multiplier to it.
struct ZoomLease {
    bool owned=false,yielded=false;
    float before=0,written=0,appliedFactor=1;
    unsigned held=0;   // times the zoom was put back in this gesture
    // a camera mod that writes its own base FOV again puts back exactly the value this zoom started from.
    // The base did not change, so the same zoom goes back on (nothing can compound); any other value still makes it yield.
    bool hold(float& current){
        if(!owned||!std::isfinite(current)||std::abs(current-written)<=.001f||std::abs(current-before)>.001f)return false;
        current=written;++held;return true;
    }
    void update(bool want,float& current,float factor=1.25f){
        if(want)hold(current);else held=0;
        if(owned&&(!std::isfinite(current)||std::abs(current-written)>.001f)){
            owned=false;yielded=true;
        }
        if(!want){if(owned)current=before;owned=false;yielded=false;return;}
        if(yielded||!std::isfinite(current)||current<5.f||current>150.f||!std::isfinite(factor)||factor<1.f||factor>20.f)return;
        if(owned&&appliedFactor==factor)return;
        if(!owned)before=current;
        appliedFactor=factor;written=zoomFov(before,factor);current=written;owned=true;
    }
};
// Waiting for the engine to finish SprintStop must not bypass ordinary ADS
// eligibility. A hold released during the transition cannot enter ADS later.
struct SprintEntry {
    std::uint32_t weapon=0;
    double remaining=0;
    void clear(){weapon=0;remaining=0;}
    void request(std::uint32_t id){weapon=id;remaining=.5;}
    bool advance(double dt,Mode mode,bool held,bool context,std::uint32_t current,bool sprinting){
        if(!weapon)return false;
        if(!context||current!=weapon||(mode==Mode::hold&&!held)){clear();return false;}
        if(std::isfinite(dt)&&dt>0)remaining-=dt;
        if(remaining<=0){clear();return false;}
        if(sprinting)return false;
        clear();return true;
    }
};
struct Reticle {
    unsigned style=0;
    float scale=1;
    unsigned color=0;
    bool operator==(const Reticle&) const = default;
};
struct Reticles {
    Reticle hip,aim;
    bool dynamicSpread=true;
    float baseGap=0.f;
    float spreadDisplayScale=1.f;
    // Caliber order: assault, SMG, pistol, DMR, sniper, shotgun.
    // -1 style / 0 size independently inherit the existing common setting.
    std::array<int,6> hipStyles{-1,-1,-1,-1,-1,-1},aimStyles{-1,-1,-1,-1,-1,-1};
    std::array<float,6> hipScales{},aimScales{};
    void clearClasses(){hipStyles.fill(-1);aimStyles.fill(-1);hipScales.fill(0);aimScales.fill(0);}
    Reticle select(bool aimed)const{return aimed?aim:hip;}
    Reticle select(bool aimed,unsigned caliber)const{
        auto result=select(aimed);
        if(caliber>=hipStyles.size())return result;
        const int selected=(aimed?aimStyles:hipStyles)[caliber];
        const float scale=(aimed?aimScales:hipScales)[caliber];
        if(selected>=0&&selected<=int(hazeReticleStyle::maximum))result.style=static_cast<unsigned>(selected);
        if(scale>0.f)result.scale=hazeReticleStyle::cleanScale(scale);
        return result; // Color remains the common setting for this aim state.
    }
};
}
