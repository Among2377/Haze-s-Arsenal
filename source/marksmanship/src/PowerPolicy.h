#pragma once
#include "PerkPolicy.h"

namespace haze::marksmanship {
enum class Power { none, overheat, curtainCall, deadEye };
// Curtain Call window 7 -> 10 real seconds.
constexpr double powerDuration(Power power, unsigned rank){
    return power==Power::overheat?(rank==1?3.0:5.0):power==Power::curtainCall?10.0:6.0;
}
enum class PowerFailure { none, invalidTime, invalidRank, wrongWeapon, notDrawn, busy, cooldown, magicka, ammunition, alreadyActive };
enum class PowerEndReason { cancelled, expired, shot };
struct PowerContext {
    std::uint32_t weapon=0;
    WeaponClass weaponClass=WeaponClass::none;
    bool drawn=false, reloading=false, cycling=false, bashing=false;
    int inventoryAmmo=0, capacity=0;
    std::uint32_t instance=0; // (G21-F04): modified-gun owner (ExtraCharge id), 0 = unmodified shared ledger
};
struct PowerEnd {
    std::uint32_t weapon=0;
    bool emptyMagazine=false;
    Power power=Power::none;
    PowerEndReason reason=PowerEndReason::cancelled;
    std::uint32_t instance=0; // the owner whose magazine is cleared; never the gun switched to
    explicit operator bool() const { return weapon!=0; }
};
struct PowerShot {
    bool enhanced=false, finale=false;
    Power power=Power::none;
    float damageBonus=0, recoilMultiplier=1, spreadMultiplier=1;
    float criticalChancePoints=0, criticalMaxHealthFraction=0;
    float slowFraction=0, slowSeconds=0;
    PowerEnd end;
};

// No clock owned here. Caller supplies finite monotonically increasing,
// UNPAUSED gameplay seconds. This class never scans actors or allocates timers.
class DeadEyeCharge {
    bool down=false, charging=false;
    int inputCamera=-1;
    double started=0;
public:
    static constexpr double duration=2;
    void reset(bool physicallyDown=false){down=physicallyDown;charging=false;started=0;inputCamera=-1;}
    void interrupt(){charging=false;started=0;} // held input cannot restart it
    float progress(double now) const {
        if(!charging||!std::isfinite(now)||now<started)return 0;
        return static_cast<float>(std::clamp((now-started)/duration,0.0,1.0));
    }
    bool active() const{return charging;}
    bool input(bool pressed,bool allowed,double now,int camera=0){
        if(!std::isfinite(now)){reset(pressed);return false;}
        // A view switch changes the input source (ADS vs primary). It is a
        // cancellation, never a charged release, even if the new source is up.
        if(inputCamera!=-1&&inputCamera!=camera){reset(pressed);inputCamera=camera;return false;}
        inputCamera=camera;
        bool fire=false;
        if(!allowed){reset(pressed);return false;}
        if(pressed&&!down){charging=true;started=now;}
        if(!pressed&&down){fire=charging&&progress(now)>=1;charging=false;started=0;}
        down=pressed;
        return fire;
    }
};

// Third-person Dead Eye charges while ADS is held.
// Only the player's own ADS exit (hold release / toggle press) may release a charged
// shot; stamina, timeout, sprint, dodge, menu, camera or weapon changes cancel it.
struct DeadEyeHold {bool pressed=false,cancel=false;};
constexpr DeadEyeHold deadEyeAdsHold(bool adsActive,bool userExit){return {adsActive,!adsActive&&!userExit};}

class PowerController {
    Power current=Power::none;
    unsigned level=0;
    std::uint32_t ownerWeapon=0, ownerInstance=0;
    int shotsLeft=0;
    double expires=0;
    std::array<double,4> nextUse{};
    DeadEyeCharge charge;
    bool zeroCooldowns=false; // Session-only test option; never serialized.
    static WeaponClass required(Power p){
        switch(p){case Power::overheat:return WeaponClass::assault;
          case Power::curtainCall:return WeaponClass::dmr;
          case Power::deadEye:return WeaponClass::sniper;default:return WeaponClass::none;}
    }
public:
    Power kind() const{return current;}
    unsigned rank() const{return level;}
    PowerEnd cancellationState() const{return {ownerWeapon,current==Power::curtainCall||current==Power::deadEye,current,PowerEndReason::cancelled,ownerInstance};}
    int remainingShots() const{return shotsLeft;}
    bool active(double now) const{return current!=Power::none&&std::isfinite(now)&&now<expires;}
    double remainingSeconds(double now) const{return active(now)?std::max(0.0,expires-now):0;}
    float remainingFraction(double now) const{
        const double duration=powerDuration(current,level);
        return static_cast<float>(std::clamp(remainingSeconds(now)/duration,0.0,1.0));
    }
    // Explicit test commands leave the active effect, charge, magazine and
    // resources intact. Loading a save restores normal cooldown rules.
    void resetCooldowns(){nextUse.fill(0);}
    bool zeroCooldownsEnabled()const{return zeroCooldowns;}
    void setZeroCooldowns(bool enabled){zeroCooldowns=enabled;if(enabled)resetCooldowns();}
    double cooldown(Power p,double now) const{
        const auto i=static_cast<unsigned>(p);
        return !zeroCooldowns&&i<nextUse.size()&&std::isfinite(now)?std::max(0.0,nextUse[i]-now):0;
    }
    // Cancellation returns the ORIGINAL weapon ledger to clear; never clear
    // whichever gun the user has switched to. Overheat keeps remaining rounds.
    PowerEnd end(PowerEndReason reason=PowerEndReason::cancelled){
        PowerEnd result{ownerWeapon,current==Power::curtainCall||current==Power::deadEye,current,reason,ownerInstance};
        current=Power::none;level=0;ownerWeapon=0;ownerInstance=0;shotsLeft=0;expires=0;charge.reset();
        return result;
    }
    // (G21-F04): the owner is (WEAP, instance). Another modified copy of the same WEAP is another gun.
    PowerEnd update(double now,std::uint32_t equipped,std::uint32_t instance,bool drawn,bool combatEnded){
        if(current==Power::none)return {};
        if(equipped!=ownerWeapon||instance!=ownerInstance||!drawn||combatEnded)return end();
        if(!active(now))return end(PowerEndReason::expired);
        return {};
    }
    PowerEnd update(double now,std::uint32_t equipped,bool drawn,bool combatEnded){return update(now,equipped,0,drawn,combatEnded);}
    PowerFailure activate(Power p,unsigned rank,const PowerContext& c,double now,float& magicka,int& loaded,bool mouseDown=false){
        const auto i=static_cast<unsigned>(p);
        if(!std::isfinite(now)||now<0)return PowerFailure::invalidTime;
        if(p==Power::none||i>=nextUse.size()||rank<1||rank>2)return PowerFailure::invalidRank;
        if(current!=Power::none)return PowerFailure::alreadyActive;
        if(!c.weapon||c.weaponClass!=required(p))return PowerFailure::wrongWeapon;
        if(!c.drawn)return PowerFailure::notDrawn;
        if(c.reloading||c.cycling||c.bashing)return PowerFailure::busy;
        if(!zeroCooldowns&&now<nextUse[i])return PowerFailure::cooldown;
        if(!std::isfinite(magicka)||magicka<150)return PowerFailure::magicka;
        const int rounds=p==Power::curtainCall?4:p==Power::deadEye?1:std::min(c.capacity,c.inventoryAmmo);
        if(rounds<=0||c.inventoryAmmo<rounds||c.capacity<=0)return PowerFailure::ammunition;
        // Validation precedes all state changes. Failure never consumes mana,
        // loaded rounds, inventory ammunition, or the cooldown.
        magicka-=150;loaded=rounds;current=p;level=rank;ownerWeapon=c.weapon;ownerInstance=c.instance;
        shotsLeft=p==Power::overheat?0:rounds;
        expires=now+powerDuration(p,rank);
        nextUse[i]=now+(zeroCooldowns?0:p==Power::overheat?55:60);
        charge.reset(mouseDown);
        return PowerFailure::none;
    }
    void interruptCharge(){charge.interrupt();}
    float chargeProgress(double now)const{return active(now)&&current==Power::deadEye?charge.progress(now):0;}
    bool charging(double now)const{return active(now)&&current==Power::deadEye&&charge.active();}
    bool chargeInput(bool pressed,bool allowed,double now,int camera=0){
        return charge.input(pressed,allowed&&current==Power::deadEye&&active(now),now,camera);
    }
    float rateMultiplier(double now)const{
        return active(now)&&current==Power::overheat?(level==1?1.2f:1.3f):1.f;
    }
    // Called AFTER projectile creation succeeds, at most once per launch.
    // Store the returned value on that projectile so the final shot retains its
    // effect after the activation window/weapon has changed.
    PowerShot previewShot(std::uint32_t weapon,double now) const {return previewShot(weapon,0,now);}
    PowerShot previewShot(std::uint32_t weapon,std::uint32_t instance,double now) const {
        PowerShot s;
        if(!active(now)||weapon!=ownerWeapon||instance!=ownerInstance)return s;
        s.enhanced=true;
        s.power=current;
        if(current==Power::overheat){
            s.damageBonus=level==1?.10f:.15f;s.recoilMultiplier=level==1?1.3f:1.4f;
        }else if(current==Power::curtainCall){
            s.finale=shotsLeft==1;s.spreadMultiplier=0;
            s.damageBonus=s.finale?(level==1?.20f:.30f):(level==1?.05f:.10f);
            s.recoilMultiplier=s.finale?2.f:1.f;
            if(!s.finale){s.slowFraction=.8f;s.slowSeconds=.5f;}
        }else if(current==Power::deadEye){
            s.damageBonus=level==1?.30f:.40f;s.criticalChancePoints=30;
            s.criticalMaxHealthFraction=.10f;
        }
        return s;
    }
    PowerShot confirmedShot(std::uint32_t weapon,double now){return confirmedShot(weapon,0,now);}
    PowerShot confirmedShot(std::uint32_t weapon,std::uint32_t instance,double now){
        auto s=previewShot(weapon,instance,now);
        if(s.enhanced && (current==Power::curtainCall||current==Power::deadEye)) {
            if(--shotsLeft==0)s.end=end(PowerEndReason::shot);
        }
        return s;
    }
    std::array<double,4> remainingCooldowns(double now) const {
        std::array<double,4> result{};
        for(unsigned i=1;i<4;++i)result[i]=cooldown(static_cast<Power>(i),now);
        return result;
    }
    void restoreCooldowns(const std::array<double,4>& values,double now){
        end();zeroCooldowns=false;nextUse.fill(0);
        constexpr std::array<double,4> maximum{0,55,60,60};
        for(unsigned i=1;i<4;++i)if(std::isfinite(values[i]))nextUse[i]=now+std::clamp(values[i],0.0,maximum[i]);
    }
};
}
