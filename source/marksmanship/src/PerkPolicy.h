#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <cstdlib>
#include <istream>
#include <string>
#include <string_view>

// Pure policies shared by the native runtime and deterministic tests.
namespace haze::marksmanship {
constexpr bool sameGunOwner(std::uint32_t form,std::uint32_t owner,std::uint32_t previousForm,std::uint32_t previousOwner){
    return form==previousForm&&owner==previousOwner;
}
// A queued refill belongs to both the magazine owner and the physical worn
// item. The second check rejects a same-WEAP equip event before its cache sync.
constexpr bool refillOwnerMatches(std::uint32_t expectedForm,std::uint32_t expectedOwner,
    std::uint32_t currentForm,std::uint32_t cachedOwner,std::uint32_t wornOwner){
    return expectedForm&&sameGunOwner(expectedForm,expectedOwner,currentForm,cachedOwner)&&expectedOwner==wornOwner;
}
enum class WeaponClass { none, assault, smg, pistol, dmr, sniper, shotgun };
// never a negative magazine, whatever the bonus (the table loader also rejects negative counts).
inline int casketReloadTarget(int stock,int capacity,int bonus){return std::max(0,std::min(stock,capacity+std::max(0,bonus)));}
inline double refreshedDodgeExpiry(double now){return now+3;}
struct ShotScope {
    bool patchEnabled=false;
    bool playerShot=false;
    bool registeredHazeWeapon=false;
    bool registeredMatchingAmmo=false;
    bool projectileConfirmed=false;
    bool bash=false;
    WeaponClass weaponClass=WeaponClass::none;
    [[nodiscard]] bool accepts() const {
        return patchEnabled&&playerShot&&registeredHazeWeapon&&registeredMatchingAmmo&&
               projectileConfirmed&&!bash&&weaponClass!=WeaponClass::none;
    }
};

template<std::size_t N>
constexpr float rankValue(unsigned rank,const std::array<float,N>& values) {
    // Invalid rank data must never grant the highest-rank effect.
    return rank>=1&&rank<=N?values[rank-1]:0.f;
}
inline float masteryDamageMultiplier(const ShotScope& s,unsigned rank) {
    return s.accepts()?1.f+rankValue(rank,std::array{.2f,.4f,.6f,.8f,1.f}):1.f;
}
// (user draw.io): one growth term while Gun Mastery is owned;
// higher Mastery ranks never repeat it. perLevel is a fraction (MCM 0.2% = .002).
inline float masteryGrowth(unsigned masteryRank,float level,float perLevel){
    if(!masteryRank||!std::isfinite(level)||!std::isfinite(perLevel))return 0.f;
    return std::clamp(level,0.f,100.f)*std::clamp(perLevel,0.f,.01f);
}
inline float assaultRecoilMultiplier(const ShotScope& s,unsigned rank) {
    return s.accepts()&&s.weaponClass==WeaponClass::assault?
        1.f-rankValue(rank,std::array{.10f,.15f,.20f,.25f,.30f}):1.f;
}
// Assault Mastery: maximum spread from rank 1, minimum (base) spread from rank 3.
// Multiplied into the authored cone, so ADS floor/cap factors stack multiplicatively.
struct SpreadScale {float base=1.f,maximum=1.f;};
inline SpreadScale assaultMasterySpread(unsigned rank){
    return {1.f-rankValue(rank,std::array{0.f,0.f,.10f,.125f,.15f}),1.f-rankValue(rank,std::array{.05f,.075f,.10f,.125f,.15f})};
}
// Bash: the larger of the engine bash and the max-health share, the latter
// capped at the Marksmanship level (Lv100 -> 100 damage). No separate hit.
inline float buttstrokeDamage(float engine,float maximumHealth,float level,unsigned rank){
    if(!rank||!std::isfinite(engine)||engine<0||!std::isfinite(maximumHealth)||maximumHealth<=0||!std::isfinite(level))return engine;
    const float share=std::min(maximumHealth*rankValue(rank,std::array{.05f,.08f,.12f}),std::clamp(level,0.f,100.f));
    return std::max(engine,share);
}
// MCM Helper INI: [Marksmanship] <key>=<float>. Invalid values keep the current one.
inline void readMarksmanshipFloat(std::istream& in,std::string_view key,float& value,float low,float high){
    std::string line;bool section=false;
    auto trim=[](std::string_view v){auto a=v.find_first_not_of(" \t\r\n");if(a==v.npos)return std::string_view{};return v.substr(a,v.find_last_not_of(" \t\r\n")-a+1);};
    while(std::getline(in,line)){
        std::string_view t=line;if(t.starts_with("\xEF\xBB\xBF"))t.remove_prefix(3);
        t=trim(t.substr(0,t.find_first_of(";#")));if(t.empty())continue;
        if(t.front()=='['){section=t=="[Marksmanship]";continue;}if(!section)continue;
        const auto eq=t.find('=');if(eq==t.npos||trim(t.substr(0,eq))!=key)continue;
        const std::string text(trim(t.substr(eq+1)));char* end=nullptr;
        const float parsed=text.empty()?NAN:std::strtof(text.c_str(),&end);
        if(end&&*end==0&&std::isfinite(parsed)&&parsed>=low&&parsed<=high)value=parsed;
    }
}
// Reductions from different perks multiply; never below zero.
inline float reduced(float scale,float reduction){return std::isfinite(reduction)?scale*std::clamp(1.f-reduction,0.f,1.f):scale;}
inline float smgMovementSpreadMultiplier(const ShotScope& s,unsigned rank,float baseMovement) {
    if(!std::isfinite(baseMovement)||baseMovement<=0)return 1.f;
    if(!s.accepts()||s.weaponClass!=WeaponClass::smg)return baseMovement;
    // Only remove the EXTRA movement penalty, never base standing spread.
    if(baseMovement<=1.f)return baseMovement;
    float reduction=rankValue(rank,std::array{.1f,.3f,.5f,.7f,.9f});
    return 1.f+(baseMovement-1.f)*(1.f-reduction);
}
// Desperado (user): charges while a pistol is drawn. desperadoInterval seconds after drawing it, or
// after the previous empowered shot, it activates and stays active until the next shot of that pistol (hit or miss),
// which carries the effect. Other shots do not restart the count. Holstering, switching guns or leaving the pistol
// class restarts it. No timeout and no separate cooldown: the interval is the cooldown.
inline constexpr double desperadoInterval=8;
class DesperadoState {
    std::uint32_t weapon=0;double chargeStart=0;bool armed=false;
public:
    void clear(){weapon=0;chargeStart=0;armed=false;}
    void cancel(){clear();}
    bool active(double now,std::uint32_t id=0)const{return armed&&weapon&&std::isfinite(now)&&(!id||id==weapon);}
    double readyAt()const{return chargeStart+desperadoInterval;}
    // Every update with the equipped weapon's id (0 or !drawn = no drawn pistol). True when it activates.
    bool observe(std::uint32_t id,double now,bool drawn=true){
        if(!std::isfinite(now)||now<0)return false;
        if(!id||!drawn){clear();return false;}
        if(id!=weapon){weapon=id;chargeStart=now;armed=false;return false;}
        if(armed||now<readyAt())return false;
        armed=true;return true;
    }
    // Every confirmed launch of a pistol: the shot made while active consumes it and restarts the count.
    bool consumeShot(std::uint32_t id,double now){
        if(!std::isfinite(now)||!active(now,id))return false;
        armed=false;chargeStart=now;return true;
    }
};
// Final cone, after authored base, bloom, stance and ADS factors. All ranks,
// including hip fire; permanent workbench previews (live=false) stay neutral.
inline float desperadoConeMultiplier(bool live,WeaponClass cls,unsigned rank,bool active){
    return live&&cls==WeaponClass::pistol&&rank>=1&&rank<=3&&active?0.f:1.f;
}
// Hit and Run: every hit restarts a short, non-stacking window.
class RestartingWindow {
    double expiry=0;
public:
    void clear(){expiry=0;}
    bool active(double now)const{return std::isfinite(now)&&now<expiry;}
    bool restart(double now,double duration){ // true when it was inactive
        if(!std::isfinite(now)||now<0||!std::isfinite(duration)||duration<=0||!std::isfinite(now+duration))return false;
        const bool fresh=!active(now);expiry=now+duration;return fresh;
    }
};

struct FirstRoundAfterReload {
    std::uint32_t weapon=0;
    bool ready=false;
    void clear(){weapon=0;ready=false;}
    void reloadCompleted(std::uint32_t id,WeaponClass cls,int loaded) {
        clear();if(id&&cls==WeaponClass::pistol&&loaded>0){weapon=id;ready=true;}
    }
    // Consume when a projectile is proven to exist, not on the input press,
    // ammo authorization, or a failed fire attempt. Copy the returned flag
    // into that projectile's metadata for use later at impact.
    bool consumeOnLaunch(const ShotScope& s,std::uint32_t id) {
        if(!s.accepts()||s.weaponClass!=WeaponClass::pistol||id!=weapon)return false;
        const bool result=ready;clear();return result;
    }
};
inline float pistolFirstRoundMultiplier(const ShotScope& s,unsigned rank,bool markedRound) {
    return s.accepts()&&s.weaponClass==WeaponClass::pistol&&markedRound?
        1.f+rankValue(rank,std::array{.15f,.30f,.45f,.60f,.80f}):1.f;
}

// The owner supplies elapsed UNPAUSED gameplay seconds, not game-calendar hours.
// No world scans, per-projectile tasks, or dynamically allocated timer objects.
template<std::size_t Capacity>
class IndependentStacks {
    std::array<double,Capacity> expiry{};
public:
    void clear(){expiry.fill(0);}
    void expire(double now) {
        if(!std::isfinite(now))return;
        for(auto& t:expiry)if(t<=now)t=0;
    }
    bool add(double now,double duration) {
        if(!std::isfinite(now)||now<0||!std::isfinite(duration)||duration<=0||!std::isfinite(now+duration))return false;
        expire(now);
        for(auto& t:expiry)if(t==0){t=now+duration;return true;}
        return false; // At cap, do not refresh older stacks.
    }
    unsigned count(double now) {
        expire(now);return static_cast<unsigned>(std::count_if(expiry.begin(),expiry.end(),[now](double t){return t>now;}));
    }
};

// Counts confirmed eligible hits only. The caller owns weapon/combat resets.
template<unsigned Threshold>
class ConsecutiveHits {
    static_assert(Threshold>0);
    unsigned hits=0;
    double last=0;
public:
    void clear(){hits=0;last=0;}
    bool hit(double now){
        if(!std::isfinite(now)||now<0){clear();return false;}
        if(now<last||now-last>=1)hits=0;
        last=now;
        if(++hits==Threshold){hits=0;return true;}
        return false;
    }
};

using PhotonCounter = ConsecutiveHits<20>;

class RefreshingStacks {
    unsigned stacks=0;
    double expiry=0;
public:
    void clear(){stacks=0;expiry=0;}
    unsigned count(double now) {
        if(now>=expiry)clear();return stacks;
    }
    bool add(double now,double duration,unsigned cap) {
        if(!cap||!std::isfinite(now)||now<0||!std::isfinite(duration)||duration<=0||!std::isfinite(now+duration))return false;
        count(now);stacks=std::min(stacks+1,cap);expiry=now+duration;return true;
    }
};

class NonRefreshingWindow {
    double expiry=0;
public:
    void clear(){expiry=0;}
    bool active(double now)const {return std::isfinite(now)&&now<expiry;}
    bool start(double now,double duration) {
        if(!std::isfinite(now)||now<0||!std::isfinite(duration)||duration<=0||!std::isfinite(now+duration)||active(now))return false;
        expiry=now+duration;return true;
    }
};

class FullMagazineBurst {
    std::uint32_t weapon=0;
    int roundsRemaining=0;
    bool eligible=false;
public:
    void cancel(){weapon=0;roundsRemaining=0;eligible=false;}
    void beginPress(const ShotScope& scope,std::uint32_t id,int loaded,int capacity) {
        cancel();
        // scope checks player/weapon identity at input; projectile confirmation
        // is deliberately checked only in onLaunch below.
        if(scope.patchEnabled&&scope.playerShot&&scope.registeredHazeWeapon&&scope.registeredMatchingAmmo&&
           !scope.bash&&scope.weaponClass==WeaponClass::smg&&id&&capacity>0&&loaded>=capacity){   // >=: a chambered round
            weapon=id;roundsRemaining=capacity;eligible=true;
        }
    }
    bool onLaunch(const ShotScope& scope,std::uint32_t id) {
        if(!scope.projectileConfirmed)return false;
        if(!eligible)return false;
        if(!scope.accepts()||scope.weaponClass!=WeaponClass::smg||id!=weapon){cancel();return false;}
        if(--roundsRemaining==0){cancel();return true;}
        return false;
    }
    // Release, interrupted reload, weapon switch, save/load and dodge call cancel.
};

inline bool shouldAwardUseXP(const ShotScope& s,bool useXPEnabled,bool liveTarget,bool eligibleHit) {
    return useXPEnabled&&s.accepts()&&liveTarget&&eligibleHit;
}
}
