#pragma once
#include "../../native/src/DiagLog.h"   // HAZE_DIAG_INFO
#include "PowerAudioPolicy.h"
#include "ShotAudioBridge.h"
#include "../../shared/NearRelay.h"
#ifdef HAZE_BUILD_SE1597
#include "ShotAudio1597.h"
namespace hazeShotAudioRuntime=shotAudioBridgeSE;
#elif defined(HAZE_BUILD_AE17104)
#include "ShotAudio17104.h"
namespace hazeShotAudioRuntime=shotAudioBridgeAE17104;
#else
namespace hazeShotAudioRuntime=shotAudioBridge;
#endif
namespace hazeSkill::audio {
inline std::array<RE::BGSSoundDescriptorForm*,6> sounds{},boostedSounds{};
inline RE::BSSoundHandle handle;
inline PowerAudioState state;
inline ActivationVolumes activationVolumes;
inline int lastCue=-1;
inline bool lastAccepted=false;
inline std::mutex audioMutex;
using WeaponSoundFn=bool(*)(RE::BSAudioManager*,RE::BSSoundHandle&,RE::BSISoundDescriptor*,std::uint32_t);
inline WeaponSoundFn originalWeaponSound=nullptr;
inline void* firingRelay=nullptr; // Process lifetime once the call is patched.
inline bool replacementInstalled=false;
inline std::atomic_uint shotToken=0,suppressed=0,shotWeapon=0;
inline bool weaponSound(RE::BSAudioManager* manager,RE::BSSoundHandle& result,
                        RE::BSISoundDescriptor* descriptor,std::uint32_t flags,
                        RE::TESObjectREFR* shooter,RE::TESObjectWEAP* weapon){
    const auto token=shotToken.load(std::memory_order_acquire);
    if(token&&shooter&&shooter->GetFormID()==0x14&&weapon){
        const bool matches=descriptor&&
            (descriptor==static_cast<RE::BSISoundDescriptor*>(weapon->attackSound)||
             descriptor==static_cast<RE::BSISoundDescriptor*>(weapon->attackSound2D));
        if(replaceWeaponShot(true,token,weapon->GetFormID(),shotWeapon.load(std::memory_order_relaxed),matches)){
            result=RE::BSSoundHandle{};++suppressed;return false;
        }
    }
    return originalWeaponSound(manager,result,descriptor,flags);
}
inline void installReplacement(){
    if(replacementInstalled||!sounds[5]||!sounds[5]->soundDescriptor)return;
    if(REL::Module::get().version()!=hazeRuntime::version)return;
    const auto fire=REL::Relocation<std::uintptr_t>{REL::ID(hazeRuntime::weaponFireID)}.address();
    const auto sound=REL::Relocation<std::uintptr_t>{REL::ID(hazeRuntime::soundID)}.address();
    const auto call=fire+hazeRuntime::soundOffset;
    // The selected bridge checks its runtime-specific offsets and registers.
    // Fail open if another patch changes the verified call or register setup.
    if(!hazeShotAudioRuntime::matches(fire,call,sound)){
        SKSE::log::error("Enhanced-shot sound replacement disabled: unverified Weapon.Fire code");return;
    }
    auto code=hazeShotAudioRuntime::relay(reinterpret_cast<std::uintptr_t>(&weaponSound));
    const std::array<std::uintptr_t,1> sites{call};
    auto relay=hazeNearRelay::allocate(sites,code.size());
    if(!relay){SKSE::log::warn("Enhanced-shot sound replacement skipped: no reachable relay; original sound retained");return;}
    auto patch=hazeNearRelay::call(call,reinterpret_cast<std::uintptr_t>(relay));
    if(!patch){VirtualFree(relay,0,MEM_RELEASE);SKSE::log::warn("Enhanced-shot sound replacement skipped: range preflight failed");return;}
    std::memcpy(relay,code.data(),code.size());
    if(!FlushInstructionCache(GetCurrentProcess(),relay,code.size())){
        VirtualFree(relay,0,MEM_RELEASE);
        SKSE::log::warn("Enhanced-shot sound replacement skipped: relay cache flush failed; original sound retained");
        return;
    }
    DWORD previousProtection=0;
    auto callAddress=reinterpret_cast<void*>(call);
    if(!VirtualProtect(callAddress,patch->size(),PAGE_EXECUTE_READWRITE,&previousProtection)){
        VirtualFree(relay,0,MEM_RELEASE);
        SKSE::log::warn("Enhanced-shot sound replacement skipped: call protection failed; original sound retained");
        return;
    }
    // Recheck under writable protection before changing a verified call site.
    // A rejected installation has no engine call pointing to this relay.
    if(!hazeShotAudioRuntime::matches(fire,call,sound)){
        DWORD ignored=0;
        const bool restored=VirtualProtect(callAddress,patch->size(),previousProtection,&ignored)!=0;
        VirtualFree(relay,0,MEM_RELEASE);
        SKSE::log::warn("Enhanced-shot sound replacement skipped: call changed; protection restored={}",restored);
        return;
    }
    // Publish the verified original before the new call can execute.
    originalWeaponSound=reinterpret_cast<WeaponSoundFn>(sound);
    std::memcpy(callAddress,patch->data(),patch->size());
    const bool flushed=FlushInstructionCache(GetCurrentProcess(),callAddress,patch->size())!=0;
    DWORD ignored=0;
    const bool restored=VirtualProtect(callAddress,patch->size(),previousProtection,&ignored)!=0;
    // Once patched, preserve the relay even if cache/protection cleanup fails.
    // Freeing it here would leave the engine's E8 call targeting released code.
    firingRelay=relay;
    replacementInstalled=true;
    if(!flushed||!restored)
        SKSE::log::warn("Enhanced-shot sound replacement patched: cache flushed={} protection restored={}",flushed,restored);
    SKSE::log::info("Enhanced-shot Weapon.Fire sound replacement installed: actor/weapon scoped");
}
inline void armShot(RE::TESObjectWEAP* weapon,std::uint32_t token){
    if(!replacementInstalled||!enabled()||!weapon||!token)return;
    if(!enhancedShotSound(powers.previewShot(weapon->GetFormID(),activeOwner,clock)))return;
    shotWeapon.store(weapon->GetFormID(),std::memory_order_relaxed);
    suppressed=0;shotToken.store(token,std::memory_order_release);
}
inline void finishShot(std::uint32_t token=0){
    auto active=shotToken.load(std::memory_order_acquire);
    if(active&&(!token||active==token)){
        shotToken.store(0,std::memory_order_release);
        HAZE_DIAG_INFO("Enhanced firing sound token={} original sound calls suppressed={}",active,suppressed.load());
    }
}
inline void stop(){
    if(handle.soundID!=RE::BSSoundHandle::kInvalidID){
        handle.SetVolume(0.f);handle.Stop();handle.FadeOutAndRelease(0);
    }
    handle=RE::BSSoundHandle{};
}
inline void setActivationVolumes(RE::StaticFunctionTag*,float overheat,float curtain,float deadEye){
    std::scoped_lock guard(audioMutex);
    activationVolumes.set(overheat,curtain,deadEye);
    SKSE::log::info("Power activation volume gains: overheat={} curtain={} deadEye={}",
        activationVolumes.gain(PowerCue::overheat),activationVolumes.gain(PowerCue::curtainCall),activationVolumes.gain(PowerCue::deadEyeActivate));
}
inline void setSoundVolumes(RE::StaticFunctionTag*,float overheat,float curtain,float deadEye,float failure,float charge,float shot,float finale){
    std::scoped_lock guard(audioMutex);
    activationVolumes.setAll({overheat,curtain,deadEye,failure,charge,shot,finale});
    // Settings apply on the next cue. Do not restart an in-flight sound when
    // crossing the normal/boosted descriptor boundary in the MCM.
}
inline void apply(AudioAction action){
    if(action.stop)stop();
    if(action.play==PowerCue::none)return;
    lastCue=static_cast<int>(action.play);lastAccepted=false;
    const bool boost=activationVolumes.boosted(action.play);
    auto sound=(boost?boostedSounds:sounds)[soundSlot(action.play)];
    auto manager=RE::BSAudioManager::GetSingleton();auto player=RE::PlayerCharacter::GetSingleton();
    if(!sound||!sound->soundDescriptor||!manager||!player){
        SKSE::log::warn("Power audio cue={} unavailable descriptor={} manager={} player={}",lastCue,sound&&sound->soundDescriptor,manager!=nullptr,player!=nullptr);return;
    }
    if(manager->GetSoundHandle(handle,sound->soundDescriptor)){
        handle.SetVolume(activationVolumes.playbackGain(action.play));
        handle.SetPosition(player->GetPosition());
        if(player->Get3D())handle.SetObjectToFollow(player->Get3D());
        lastAccepted=handle.Play();
    }
    HAZE_DIAG_INFO("Power audio cue={} form={:08X} accepted={} handle={} gain={}",lastCue,sound->GetFormID(),lastAccepted,handle.soundID,activationVolumes.gain(action.play));
}
inline void event(DeadEyeAudioEvent event){
    std::scoped_lock guard(audioMutex);
    if(enabled())apply(state.event(event,clock));
}
inline void init(){
    auto data=RE::TESDataHandler::GetSingleton();if(!data||!level)return;
    for(unsigned i=0;i<sounds.size();++i){
        sounds[i]=data->LookupForm<RE::BGSSoundDescriptorForm>(0x8B0+i,plugin);
        boostedSounds[i]=data->LookupForm<RE::BGSSoundDescriptorForm>(0x8C0+i,plugin);
        SKSE::log::info("Power audio slot={} local={:03X} ready={}",i,0x8B0+i,sounds[i]&&sounds[i]->soundDescriptor);
    }
    deadEyeAudio=event;
    installReplacement();
}
inline void clear(){
    std::scoped_lock guard(audioMutex);finishShot();stop();state.reset();lastCue=-1;lastAccepted=false;
}
inline void play(Power power,bool success){
    syncPowerTime();
    std::scoped_lock guard(audioMutex);
    if(!enabled())return;
    const auto raw=static_cast<unsigned>(power);
    if(success&&(raw<1||raw>3))return;
    const unsigned i=success?raw-1:3;
    apply(state.replace(static_cast<PowerCue>(i),clock));
}
}
