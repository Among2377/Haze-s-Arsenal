#include "PowerTimePolicy.h"
#include "PowerAudioPolicy.h"
#include "NoticePolicy.h"
#include "../../native/src/ReloadKeyPolicy.h"
#include <iostream>
#include <cstdlib>
using namespace haze::marksmanship;
unsigned checks=0;
void check(bool b,const char* m){++checks;if(!b){std::cerr<<m<<'\n';std::exit(1);}}
int main(){
    ufg::ReloadKeyLatch key;
    check(!key.route(19,true,false,false),"holstered/menu reload key passes through");
    check(!key.route(19,false,false,false),"mid-hold draw does not steal another mod's press");
    check(key.route(19,true,false,true),"fresh drawn gun press is claimed");
    check(key.route(19,false,false,false),"owned held event stays hidden");
    check(!key.route(20,true,false,false),"unrelated simultaneous key is preserved");
    check(key.route(19,false,true,false)&&!key.active(),"release remains hidden after menu or holster");
    key.route(19,true,false,true);
    check(!key.route(19,true,false,false),"fresh menu press recovers from lost release");
    check(key.route(34,true,false,true)&&key.route(34,false,true,false),"custom reload key supported");
    PowerTimePolicy t;
    check(t.external(.75f)==.75f,"inactive timer leaves zoom intact");
    check(t.change(Power::curtainCall,1,.75f)==.4f,"curtain (0.4x) overrides already active eagle eye");
    check(t.change(Power::curtainCall,2,.4f)==.4f,"curtain rank 2 remains 0.4x");
    check(t.external(.75f)==.4f,"eagle eye cannot multiply curtain time");
    check(t.external(1.f)==.4f,"zoom release cannot cancel power slow");
    check(t.change(Power::none,0,.6f)==1.f,"power end restores latest zoom-release request");
    check(t.change(Power::deadEye,1,.5f)==.2f,"dead eye rank 1 overrides argos eye");
    check(t.external(.5f)==.2f,"argos eye cannot multiply dead eye time");
    check(t.change(Power::deadEye,2,.2f)==.1f,"dead eye rank 2 uses 0.1x");
    check(t.external(.5f)==.1f,"argos eye cannot multiply dead eye rank 2 time");
    check(t.change(Power::none,0,.1f)==.5f,"still held zoom restored after rank 2 power");
    check(t.external(.35f)==.35f,"external slow passes after power ends");
    t.change(Power::deadEye,2,.35f);
    check(t.external(0)==0,"zero pause request is never converted to active time");
    check(t.change(Power::none,0,0)==.35f,"zero did not poison restoration");
    for(unsigned rank:{1u,2u})check(powerTimeScale(Power::overheat,rank)==1.f,"overheat has no time slowdown");
    for(auto p:{Power::curtainCall,Power::deadEye}){
        PowerController c;float mana=500;int rounds=0;
        PowerContext ctx{42,p==Power::curtainCall?WeaponClass::dmr:WeaponClass::sniper,true,false,false,false,20,20};
        c.activate(p,2,ctx,0,mana,rounds);double real=0;
        c.chargeInput(true,true,0);
        for(int i=0;i<120;++i)real+=unpausedRealDelta(1.f/60);
        check(real>=2&&real<2.001,"real clock remains two seconds under slow time");
        if(p==Power::deadEye)check(c.chargeInput(false,true,real),"dead eye charges in two real seconds");
        const double deadline=p==Power::curtainCall?10.0:6.0;
        check(c.active(deadline-.001)&&!c.active(deadline),"curtain ten and dead eye six real second deadlines");
        check(c.active(6)==(p==Power::curtainCall),"only curtain stays active at six real seconds");
        check(c.cooldown(p,0)==60,"curtain and dead eye cooldown sixty");
        auto end=c.update(deadline,42,true,false);check(end.reason==PowerEndReason::expired,"expiry emits restoration event");
    }
    PowerController old;old.restoreCooldowns({0,60,120,200},0);
    check(old.cooldown(Power::overheat,0)==55&&old.cooldown(Power::curtainCall,0)==60&&old.cooldown(Power::deadEye,0)==60,"old saved cooldowns clamp to new limits");
    ActivationVolumes a;a.setAll({0,50,100,125,140,175,200});
    for(unsigned i=0;i<7;++i){auto cue=static_cast<PowerCue>(i);check(a.playbackGain(cue)<=1&&a.playbackGain(cue)>=0,"engine volume never exceeds native clamp");}
    check(a.gain(PowerCue::curtainShot)==2&&a.gain(PowerCue::deadEyeShot)==1.75f,"shared shot file has independent gains");
    check(soundSlot(PowerCue::curtainShot)==soundSlot(PowerCue::deadEyeShot),"both powers use requested same sound");
    PowerAudioState audio;check(audio.event(DeadEyeAudioEvent::curtainFired,1).play==PowerCue::curtainShot,"finale selects own gain channel");
    check(procNoticeText("HitRun",1,3,5,true)=="HitRun (3/5중첩)","center stack remains on the effect line");
    check(procNoticeText("RunGun",1,2,2)=="RunGun (2/2중첩)","engine stack remains inline");
    check(procNoticeText("HitRun",1,0,5,true).empty(),"expired stacks cannot be displayed");
    std::cout<<"PASS "<<checks<<" feedback boundary checks; game integration pending.\n";
}
