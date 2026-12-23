#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "MinigunAudioPolicy.h"
namespace hazeMinigunAudio {
// the start/stop descriptors live in the core plugin (project/effects_audio/minigun_sounds.py),
// not in the trial plugin Haze_Arsenal_MinigunSound.esp. The fire descriptors 003713/003714 are linked by the WEAP.
inline constexpr std::uint32_t startLocal=0x3715,stopLocal=0x3716;
inline constexpr auto corePlugin="Haze_Arsenal.esp";
inline Burst burst;
inline RE::BSSoundHandle cueHandle;
inline void stop(){
    if(cueHandle.IsValid())cueHandle.Stop();
    cueHandle=RE::BSSoundHandle{};
}
// Plugin forms live for the whole process; resolve each once after the data is loaded.
inline RE::BGSSoundDescriptorForm* descriptor(bool start){
    static std::array<RE::BGSSoundDescriptorForm*,2> forms{};
    static std::array<bool,2> missing{};
    auto& form=forms[start?0:1];
    if(form||missing[start?0:1])return form;
    const auto data=RE::TESDataHandler::GetSingleton();if(!data)return nullptr;
    form=data->LookupForm<RE::BGSSoundDescriptorForm>(start?startLocal:stopLocal,corePlugin);
    if(!form){
        missing[start?0:1]=true;
        SKSE::log::warn("Haze minigun {} descriptor {:06X} missing in {}; install the matching plugin (firing unaffected)",start?"start":"stop",start?startLocal:stopLocal,corePlugin);
    }
    return form;
}
// Player update only, outside the Haze state lock. One exclusive cue handle:
// restarting during outro stops it; releasing during intro stops it.
inline void update(RE::PlayerCharacter* p,Context owner,std::uint64_t shots,bool allowed,bool continuing,Context receipt){
    const auto cue=burst.update(owner,shots,allowed,continuing,receipt);
    if(cue==Cue::none)return;
    stop();
    if(cue==Cue::cancel||!p)return;
    auto audio=RE::BSAudioManager::GetSingleton();
    auto form=descriptor(cue==Cue::start);
    const bool accepted=form&&audio&&audio->GetSoundHandle(cueHandle,form->soundDescriptor);
    if(accepted){cueHandle.SetPosition(p->GetPosition());cueHandle.SetObjectToFollow(p->Get3D());cueHandle.Play();}
    static unsigned logs=0;
    if(logs++<24)HAZE_DIAG_INFO("Haze minigun transition cue={} accepted={} shots={}; exclusive start/stop handle",cue==Cue::start?"start":"stop",accepted,shots);
}
}
