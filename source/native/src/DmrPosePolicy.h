#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "GunTraits.h"
namespace hazePose {
// H1: classes come from the gun table (class 3 = DMR, class 4 = sniper except retired slots, automatic fire mode).
constexpr const Variant* row(std::uint32_t id){for(const auto& v:variantDefaults)if(v.id==id)return &v;return nullptr;}
// follow-up 2: what the pose rules read. cls / automatic = the held instance's effective class and own action
// (no selector) - or, through the id overloads, the base row's. keepsIdle / akimbo / retired stay bound to the base id.
struct Profile {unsigned cls=99;bool automatic=false,retired=false,keepsIdle=false,akimbo=false,owned=false;};   // owned: AR / SMG press owned (trial)
constexpr Profile profileOf(std::uint32_t id){
    Profile p{};p.keepsIdle=id==0x1030;p.akimbo=hazeGun::akimbo(id);p.retired=hazeGun::retired(id);   // the Minigun: braced idle
    if(const auto v=row(id)){p.cls=v->cal;p.automatic=v->mode==ufg::FireMode::automatic;}
    return p;
}
constexpr bool isDmr(const Profile& p) {return p.cls==3;}
constexpr bool isSniper(const Profile& p) {return p.cls==4&&!p.retired;}
constexpr bool isAutomatic(const Profile& p) {return p.automatic;}
// pistols and revolvers (class 2) also raise to the ADS pose on a hip shot and hold it like DMRs.
constexpr bool isPistol(const Profile& p) {return p.cls==2&&!p.retired;}
// Click-down guns: the hip shot waits one animation update for the ADS pose, holds it 1 s and turns to the crosshair.
constexpr bool hipPose(const Profile& p) {return isDmr(p)||isSniper(p)||isPistol(p)||(p.owned&&!p.akimbo);}
// The Minigun uses its original braced idle while firing and while zoomed.
constexpr bool keepsIdlePose(const Profile& p) {return p.keepsIdle;}
constexpr bool bracedFiringFacing(const Profile& p,bool firing) {return keepsIdlePose(p)&&firing;}
constexpr bool supported(const Profile& p) {return !keepsIdlePose(p)&&(hipPose(p)||isAutomatic(p));}
// FP forward-ready gestures are independent of third-person
// yaw following. Akimbo owns its separate preparation and never uses ADS.
constexpr bool hipView(int view,const Profile& p) {
    return view==9?hipPose(p):view==0&&(isDmr(p)||isSniper(p));
}
constexpr bool holdView(int view,const Profile& p) {return view==9||hipView(view,p);}
constexpr bool adsReadyView(int view,const Profile& p) {
    return !p.akimbo&&(view==0||(view==9&&!keepsIdlePose(p)));
}
// The base gun (core table row) by id - the same answers as before follow-up 2.
constexpr bool isDmr(std::uint32_t id) {return isDmr(profileOf(id));}
constexpr bool isSniper(std::uint32_t id) {return isSniper(profileOf(id));}
constexpr bool isAutomatic(std::uint32_t id) {return isAutomatic(profileOf(id));}
constexpr bool isPistol(std::uint32_t id) {return isPistol(profileOf(id));}
constexpr bool hipPose(std::uint32_t id) {return hipPose(profileOf(id));}
constexpr bool keepsIdlePose(std::uint32_t id) {return id==0x1030;}
constexpr bool bracedFiringFacing(std::uint32_t id,bool firing) {return bracedFiringFacing(profileOf(id),firing);}
constexpr bool supported(std::uint32_t id) {return supported(profileOf(id));}
constexpr bool hipView(int view,std::uint32_t id) {return hipView(view,profileOf(id));}
constexpr bool holdView(int view,std::uint32_t id) {return holdView(view,profileOf(id));}
constexpr bool adsReadyView(int view,std::uint32_t id) {return adsReadyView(view,profileOf(id));}
struct Hold {
    double remaining=0;
    std::uint32_t weapon=0;
    bool wasAiming=false;
    void clear(){remaining=0;weapon=0;wasAiming=false;}
    void shot(std::uint32_t id){shot(id,profileOf(id));}
    void shot(std::uint32_t id,const Profile& p){if(supported(p)){weapon=id;remaining=isAutomatic(p)?1.5:1.0;}}
    // A completed sniper bolt has no post-shot hold left: the cycle correctly
    // hid it while the action was working. Rearm only after completion proof,
    // never for a magazine reload, interruption or an unsupported weapon.
    bool cycleCompleted(std::uint32_t id){return cycleCompleted(id,profileOf(id));}
    bool cycleCompleted(std::uint32_t id,const Profile& p){if(!isSniper(p))return false;shot(id,p);return true;}
    bool advance(double dt,std::uint32_t equipped,bool allowed,bool aiming){return advance(dt,equipped,profileOf(equipped),allowed,aiming);}
    bool advance(double dt,std::uint32_t equipped,const Profile& p,bool allowed,bool aiming){
        if(!allowed||equipped!=weapon||!supported(p)){clear();return false;}
        if(std::isfinite(dt)&&dt>0)remaining=std::max(0.0,remaining-dt);
        // Automatic fire ends on trigger release. Keep a full tail even if the
        // player held an empty magazine; a shot must have armed this state first.
        if(isAutomatic(p)&&wasAiming&&!aiming)remaining=1.5;
        wasAiming=aiming;
        // DMR/sniper click-down fire is independent of a held trigger: the pose lasts
        // one second after the latest confirmed shot, including while moving
        // or sneaking. Automatic bursts may retain their existing held stance.
        if(remaining<=0&&(!isAutomatic(p)||!aiming)){clear();return false;}
        return weapon!=0;
    }
};
// the facing of a POSE-ready pack gun after a proved hip shot. The pack keeps its own
// ready idle (no ADS pose layer, no click-down pose wait); only the third-person yaw turns to the camera, like the hold of
// a Haze DMR. Bound to one weapon form, instance and fire session: a refused / empty shot never arms it, another gun,
// instance or session (load) ends it at once. The shot itself already follows the camera ray (per-launch aim), so the
// first shot is not delayed for a turn.
struct ShotFacing {
    double remaining = 0;
    std::uint32_t weapon = 0, instance = 0; std::uint64_t session = 0;
    void clear() { remaining = 0; weapon = instance = 0; session = 0; }
    void shot(std::uint32_t form, std::uint32_t inst, std::uint64_t s, bool automatic) { weapon = form; instance = inst; session = s; remaining = automatic ? 1.5 : 1.0; }
    bool advance(double dt, std::uint32_t form, std::uint32_t inst, std::uint64_t s, bool allowed) {
        if (!weapon) return false;
        if (!allowed || form != weapon || inst != instance || s != session) { clear(); return false; }
        if (std::isfinite(dt) && dt > 0) remaining = std::max(0.0, remaining - dt);
        if (remaining <= 0) { clear(); return false; }
        return true;
    }
};
struct PreparationGate {
    std::uint32_t weapon=0;
    std::uint64_t epoch=0, preparedAt=0;
    int view=9;
    Profile profile{};
    void clear(){weapon=0;epoch=preparedAt=0;view=9;profile={};}
    bool acceptsView(int current)const{return view==current&&hipView(current,profile);}
    // Publishing GLOB / BowDraw immediately before synchronous Weapon.Fire
    // does not evaluate the pose. Permit exactly one actor animation update
    // for a fresh neutral hip shot. Existing ADS/ready holds fire immediately,
    // and subsequent shots preserve the configured cadence. Call before
    // consuming the tap; cancellation must clear this with the input epoch.
    bool defer(std::uint32_t id,std::uint64_t inputEpoch,std::uint64_t updateSerial,bool alreadyReady,int currentView=9){
        return defer(id,profileOf(id),inputEpoch,updateSerial,alreadyReady,currentView);}
    bool defer(std::uint32_t id,const Profile& p,std::uint64_t inputEpoch,std::uint64_t updateSerial,bool alreadyReady,int currentView=9){
        if(!hipPose(p)){clear();return false;}
        if(weapon==id&&epoch==inputEpoch&&view==currentView){
            if(preparedAt==updateSerial)return true;
            clear();return false;
        }
        clear();
        if(alreadyReady)return false;
        weapon=id;profile=p;epoch=inputEpoch;preparedAt=updateSerial;view=currentView;return true;
    }
};
}
