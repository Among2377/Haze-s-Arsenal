#pragma once
#include <algorithm>
#include <cmath>
#include <string_view>

namespace hazeADS {
// The engine wrapper owns the actual ForceFirst/ThirdPerson call and decides
// whether it is safe to make one. The bool returned by CommonLib's Force*
// methods is NOT a receipt; only observing camera 0/9 completes this lease.
enum class ViewAction { none, firstPerson, thirdPerson };
struct ViewStep {
    ViewAction action=ViewAction::none;
    bool ready=false;
    bool cancel=false;
};
constexpr bool ordinaryView(int camera){return camera==0||camera==9;}
constexpr bool povInput(std::string_view action){
    return action=="Toggle POV"||action=="Zoom In"||action=="Zoom Out";
}

// A transient, single-gesture lease. No camera pointers, actor state, engine
// controls, FOV or save data live here. Ordinary 1P ADS keeps 1P.
// the scope overlay is first person - a scope ADS begun in 3P owes a later 3P restoration
// (begin(9,true)); one begun in 1P keeps 1P. Cycle-return intent
// is passed as keepIntent=true even while ADS itself is temporarily suspended.
// a third-person tap ADS of a gun without a scope overlay
// acquires first person the same way and owes a later third-person restoration (begin(9,false,true)).
class ViewLease {
    enum class Phase { idle, normal, acquire, acquired, drain, restore };
    Phase phase_=Phase::idle;
    int original_=-1,target_=-1;
    bool issued_=false;
    double elapsed_=0;

    void returning(){phase_=Phase::restore;issued_=false;elapsed_=0;}
    void draining(){phase_=Phase::drain;issued_=false;elapsed_=0;}
    void count(double dt){if(std::isfinite(dt)&&dt>0)elapsed_+=std::min(dt,.25);}
    static constexpr ViewAction toward(int camera){return camera==9?ViewAction::thirdPerson:ViewAction::firstPerson;}
    bool returnsHome() const{return phase_==Phase::acquire||phase_==Phase::acquired||restoring();}
public:
    static constexpr double requestTimeout=1.;
    void reset(){phase_=Phase::idle;original_=-1;target_=-1;issued_=false;elapsed_=0;}
    bool active() const{return phase_!=Phase::idle;}
    bool acquiring() const{return phase_==Phase::acquire;}
    bool restoring() const{return phase_==Phase::restore||phase_==Phase::drain;}
    bool blocksPOV() const{return active();}
    int originalView() const{return original_;}
    bool returnsToFirst() const{return original_==0&&returnsHome();}
    bool returnsToThird() const{return original_==9&&returnsHome();}
    bool ready(int camera) const{
        return (phase_==Phase::normal&&camera==original_)||
               (phase_==Phase::acquired&&camera==target_);
    }
    // A third-person lease already aiming (shoulder) that a tap turned into the ADS: acquire first person now (owes the
    // third-person return like begin(9,false,true)). Only from the plain third-person phase (nothing owed yet).
    bool acquireFirst(){
        if(phase_!=Phase::normal||original_!=9)return false;
        target_=0;phase_=Phase::acquire;issued_=false;elapsed_=0;return true;
    }
    bool begin(int camera,bool scope,bool firstFromThird=false){
        if(active()||!ordinaryView(camera))return false;
        original_=camera;issued_=false;elapsed_=0;
        if(camera==9&&(scope||firstFromThird)){target_=0;phase_=Phase::acquire;}   // the scope too
        else {target_=camera;phase_=Phase::normal;}
        return true;
    }
    // keepIntent: a live ADS gesture OR an automatic cycle-return intent.
    // safeToForce: live same-session player, ordinary gameplay camera, no
    // menu/killmove/death/mount/furniture/external camera ownership. A false
    // value defers only a camera request, never fabricates engine state.
    ViewStep advance(int camera,bool keepIntent,bool safeToForce,double dt){
        if(!active())return {};
        bool cancel=false;
        if(!keepIntent&&!restoring()){
            // A Force* request may be asynchronous. Releasing while still in the
            // original view cannot discard an issued request: it might arrive next tick.
            // Retain a bounded drain window and restore any late receipt.
            if(phase_==Phase::acquire&&issued_)draining();
            else if(returnsHome())returning();
            else {reset();return {};}
        }
        if(phase_==Phase::normal){
            if(camera!=original_){reset();return {ViewAction::none,false,true};}
            return {ViewAction::none,true,false};
        }
        if(phase_==Phase::acquired){
            if(camera==target_)return {ViewAction::none,true,false};
            // A forced camera wins (death/killmove/another mod). Stop ADS and
            // defer our owed return instead of forcing the target view again.
            returning();cancel=true;
        }
        if(phase_==Phase::acquire){
            if(camera==target_){phase_=Phase::acquired;issued_=false;elapsed_=0;return {ViewAction::none,true,false};}
            if(issued_){
                count(dt);
                if(elapsed_>=requestTimeout){draining();cancel=true;}
            }
            if(phase_==Phase::acquire){
                if(camera==original_&&safeToForce&&!issued_){issued_=true;elapsed_=0;return {toward(target_),false,false};}
                return {};
            }
        }
        if(phase_==Phase::drain){
            if(camera==target_)returning();
            else {
                count(dt);
                if(elapsed_>=requestTimeout)reset();
                return {ViewAction::none,false,cancel};
            }
        }
        if(phase_==Phase::restore){
            if(camera==original_){reset();return {ViewAction::none,false,cancel};}
            if(issued_){
                count(dt);
                if(elapsed_>=requestTimeout){reset();return {ViewAction::none,false,true};}
            }else if(camera==target_&&safeToForce){
                issued_=true;elapsed_=0;return {toward(original_),false,cancel};
            }
        }
        return {ViewAction::none,false,cancel};
    }
};
// V9: the third-person zoom a first-person ADS left. The engine's
// zoom offset runs from about -0.2 (closest) to 1, so a negative value is a real distance; the old code used -1 / "< 0" as
// "nothing kept" and never put a close camera back.
class ZoomReturn {
    bool have_=false;
    float zoom_=0;
    int writes_=0;
public:
    static constexpr int updates=3;   // the switch itself puts the camera at its closest zoom, also in the next updates
    void reset(){have_=false;zoom_=0;writes_=0;}
    bool kept() const{return have_;}
    float zoom() const{return zoom_;}
    void leave(float zoom){if(!std::isfinite(zoom))return;have_=true;zoom_=zoom;writes_=0;}
    void home(){if(have_)writes_=updates;}   // our own third-person request was made
    // One update; aiming = ADS or a view lease is live. True: write zoom() into the third-person state now.
    // Also covers a return the lease did not ask for (the engine or another mod put the view back).
    bool tick(int camera,bool aiming){
        if(!have_)return false;
        if(camera!=9){if(!aiming)reset();return false;}
        if(writes_==0){if(aiming)return false;writes_=updates;}   // still on the way out, or brought home by someone else
        if(--writes_==0)have_=false;
        return true;
    }
};
}
