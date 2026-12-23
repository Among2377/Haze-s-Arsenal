#include "PowerAudioPolicy.h"
#include <cstdlib>
#include <iostream>
using namespace haze::marksmanship;
unsigned checks=0;
void check(bool ok,const char* message){++checks;if(!ok){std::cerr<<message<<'\n';std::exit(1);}}
int main(){
    ActivationVolumes volume;
    check(volume.gain(PowerCue::overheat)==2.f,"default is requested 200 percent");
    volume.set(0,50,75);
    check(volume.gain(PowerCue::overheat)==0.f,"zero mutes overheat");
    check(volume.gain(PowerCue::curtainCall)==.5f,"curtain call has independent half volume");
    check(volume.gain(PowerCue::deadEyeActivate)==.75f,"dead eye activation has independent volume");
    for(auto cue:{PowerCue::failure,PowerCue::deadEyeCharge,PowerCue::deadEyeShot,PowerCue::none})
        check(volume.gain(cue)==(cue==PowerCue::none?1.f:2.f),"activation controls cannot alter other cues");
    volume.set(-10,200,std::numeric_limits<float>::quiet_NaN());
    check(volume.gain(PowerCue::overheat)==0.f&&volume.gain(PowerCue::curtainCall)==2.f&&volume.gain(PowerCue::deadEyeActivate)==2.f,"invalid settings are bounded with safe defaults");
    const std::array<std::uint32_t,3> originalSounds{100,101,0};
    check(replaceShotSound(true,true,100,originalSounds),"authorized player shot replaces 3D attack sound");
    check(replaceShotSound(true,true,101,originalSounds),"authorized player shot replaces 2D attack sound");
    check(!replaceShotSound(false,true,100,originalSounds),"NPC using same weapon retains its original sound");
    check(!replaceShotSound(true,false,100,originalSounds),"ordinary player shot retains its original sound");
    check(!replaceShotSound(true,true,999,originalSounds),"unrelated player sounds are preserved");
    check(!replaceShotSound(true,true,0,originalSounds),"empty descriptor slots cannot match");
    for(float input:{0.f,1.f,50.f,100.f,101.f,200.f,300.f,400.f}){
        volume.setAll({input,input,input,input,input,input,input});
        for(int i=0;i<7;++i){auto cue=static_cast<PowerCue>(i);
            check(std::abs(volume.gain(cue)-std::min(input,300.f)*.01f)<.00001f,"all seven channels support 0..300 percent");
            check(volume.playbackGain(cue)>=0&&volume.playbackGain(cue)<=1,"engine gain never exceeds clamp");
        }
    }
    check(replaceWeaponShot(true,7,42,42,true),"only authorized gun sound is replaced");
    check(!replaceWeaponShot(false,7,42,42,true),"NPC same gun unaffected");
    check(!replaceWeaponShot(true,0,42,42,true),"ordinary shot unaffected");
    check(!replaceWeaponShot(true,7,43,42,true),"other weapon unaffected");
    check(!replaceWeaponShot(true,7,42,42,false),"special effect and unrelated descriptors unaffected");
    PowerAudioState audio;
    auto a=audio.replace(PowerCue::deadEyeActivate,0);
    check(a.stop&&a.play==PowerCue::deadEyeActivate,"activation replaces previous power cue");
    a=audio.event(DeadEyeAudioEvent::chargeStart,.05);
    check(a.stop&&a.play==PowerCue::deadEyeCharge,"immediate charge cuts activation tail");
    a=audio.event(DeadEyeAudioEvent::fired,2.05);
    check(a.stop&&a.play==PowerCue::deadEyeShot,"actual shot replaces charge with no overlap");
    check(!audio.event(DeadEyeAudioEvent::chargeCancel,2.06).stop,"late charge cancellation cannot cut the shot");
    check(!audio.event(DeadEyeAudioEvent::cancelled,2.06).stop,"ability completion cannot cut the shot");
    audio.event(DeadEyeAudioEvent::chargeStart,3);
    a=audio.event(DeadEyeAudioEvent::chargeCancel,3.5);
    check(a.stop&&a.play==PowerCue::none,"early release stops charge without a false shot");
    a=audio.event(DeadEyeAudioEvent::chargeStart,4);
    check(a.play==PowerCue::deadEyeCharge,"fresh click can restart charge after interruption");
    a=audio.event(DeadEyeAudioEvent::expired,6);
    check(!a.stop&&a.play==PowerCue::none&&audio.cue()==PowerCue::deadEyeCharge,"six-second expiry preserves the remaining charge clip");
    a=audio.replace(PowerCue::curtainCall,6.1);
    check(a.stop&&a.play==PowerCue::curtainCall,"another ability replaces the expired charge tail");
    check(!audio.event(DeadEyeAudioEvent::cancelled,6.2).stop,"dead eye cancellation cannot stop another ability");
    a=audio.replace(PowerCue::failure,6.3);
    check(a.stop&&a.play==PowerCue::failure,"failure feedback uses the same exclusive channel");
    check(!audio.replace(PowerCue::failure,6.4).stop,"held failure spam does not continually restart audio");
    audio.reset();
    check(audio.cue()==PowerCue::none&&audio.replace(PowerCue::failure,0).play==PowerCue::failure,"load reset clears cue and failure throttle");

    PowerController power;PowerContext ctx{42,WeaponClass::sniper,true,false,false,false,10,5};
    float mana=150;int loaded=0;
    power.activate(Power::deadEye,1,ctx,0,mana,loaded);
    power.chargeInput(true,true,.05);
    check(power.chargeInput(false,true,2.05),"charged release authorizes a shot");
    check(!power.confirmedShot(99,2.05).enhanced&&power.kind()==Power::deadEye,"unrelated projectile cannot trigger dead eye shot sound");
    auto shot=power.confirmedShot(42,2.05);
    check(shot.end.power==Power::deadEye&&shot.end.reason==PowerEndReason::shot,"confirmed dead eye projectile carries the fire event after ending ability");
    check(!power.confirmedShot(42,2.06).end,"duplicate completion cannot trigger a second shot cue");
    mana=150;power.activate(Power::deadEye,1,ctx,200,mana,loaded);power.chargeInput(true,true,204);
    auto end=power.update(206,42,true,false);
    check(end.power==Power::deadEye&&end.reason==PowerEndReason::expired,"timeout is distinguished from cancellation");
    check(!power.chargeInput(false,true,206.1),"remaining audio after expiry cannot fire a projectile");
    mana=150;power.activate(Power::deadEye,1,ctx,400,mana,loaded);
    end=power.update(401,99,true,false);
    check(end.reason==PowerEndReason::cancelled,"weapon switch cancels instead of allowing a timeout tail");
    mana=150;power.activate(Power::deadEye,1,ctx,600,mana,loaded);
    end=power.update(606,42,true,true);
    check(end.reason==PowerEndReason::cancelled,"combat-end cancellation takes precedence at the exact timeout");
    audio.reset();a=audio.replace(PowerCue::overheat,0);
    check(a.play==PowerCue::overheat&&a.play!=PowerCue::none,"overheat cue zero is playable, not the none sentinel");
    check(audio.replace(PowerCue::curtainCall,1).stop,"curtain call replaces the overheat cue");
    std::cout<<"PASS: "<<checks<<" audio lifecycle checks; no in-game verification.\n";
}
