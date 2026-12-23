#pragma once
#include "PowerPolicy.h"

namespace haze::marksmanship {
// Values match SNDR slots 8B0..8B5. This channel controls power cues only.
enum class PowerCue { none=-1, overheat, curtainCall, deadEyeActivate, failure, deadEyeCharge, deadEyeShot, curtainShot };
enum class DeadEyeAudioEvent { chargeStart, chargeCancel, expired, cancelled, fired, curtainFired };
class ActivationVolumes {
    std::array<float,7> gains{2.f,2.f,2.f,2.f,2.f,2.f,2.f};
public:
    void setAll(const std::array<float,7>& percentages){
        for(unsigned i=0;i<gains.size();++i)
            gains[i]=std::isfinite(percentages[i])?std::clamp(percentages[i],0.f,300.f)*.01f:2.f;
    }
    // Preserve the native signature for older saved Papyrus stacks.
    void set(float overheat,float curtain,float deadEye){
        for(unsigned i=0;i<3;++i){float value=std::array<float,3>{overheat,curtain,deadEye}[i];
            gains[i]=std::isfinite(value)?std::clamp(value,0.f,300.f)*.01f:2.f;}
    }
    float gain(PowerCue cue)const{
        auto i=static_cast<int>(cue);return i>=0&&i<7?gains[i]:1.f;
    }
    bool boosted(PowerCue cue)const{return gain(cue)>1.f;}
    float playbackGain(PowerCue cue)const{return gain(cue)/(boosted(cue)?3.f:1.f);}
};
constexpr unsigned soundSlot(PowerCue cue){return cue==PowerCue::curtainShot?5:static_cast<unsigned>(cue);}
struct AudioAction {
    bool stop=false;
    PowerCue play=PowerCue::none;
};
inline bool replaceShotSound(bool player,bool armed,std::uint32_t sound,
                             const std::array<std::uint32_t,3>& originals){
    return player&&armed&&sound&&std::find(originals.begin(),originals.end(),sound)!=originals.end();
}
inline bool replaceWeaponShot(bool player,std::uint32_t token,std::uint32_t weapon,
                              std::uint32_t authorizedWeapon,bool descriptorMatches){
    return player&&token&&weapon&&weapon==authorizedWeapon&&descriptorMatches;
}
inline bool enhancedShotSound(const PowerShot& shot){
    return shot.enhanced&&(shot.power==Power::deadEye||(shot.power==Power::curtainCall&&shot.finale));
}
inline bool enhancedShotEnd(const PowerEnd& end){
    return end&&end.reason==PowerEndReason::shot&&(end.power==Power::deadEye||end.power==Power::curtainCall);
}
class PowerAudioState {
    PowerCue current=PowerCue::none;
    double failureDue=0;
public:
    PowerCue cue() const{return current;}
    void reset(){current=PowerCue::none;failureDue=0;}
    AudioAction replace(PowerCue next,double now){
        if(next==PowerCue::none||!std::isfinite(now))return {};
        if(next==PowerCue::failure){
            if(now<failureDue)return {};
            failureDue=now+.3;
        }
        current=next;return {true,next};
    }
    AudioAction event(DeadEyeAudioEvent event,double now){
        switch(event){
        case DeadEyeAudioEvent::chargeStart:return replace(PowerCue::deadEyeCharge,now);
        case DeadEyeAudioEvent::fired:return replace(PowerCue::deadEyeShot,now);
        case DeadEyeAudioEvent::curtainFired:return replace(PowerCue::curtainShot,now);
        case DeadEyeAudioEvent::expired:return {}; // Finish the remaining clip.
        case DeadEyeAudioEvent::chargeCancel:
            if(current!=PowerCue::deadEyeCharge)return {};
            break;
        case DeadEyeAudioEvent::cancelled:
            if(current!=PowerCue::deadEyeCharge&&current!=PowerCue::deadEyeActivate)return {};
            break;
        }
        current=PowerCue::none;return {true,PowerCue::none};
    }
};
}
