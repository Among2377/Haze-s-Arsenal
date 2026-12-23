#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
// Haze ADS owns FOV/time/stamina independently of vanilla BowZoomStart. That
// handler also requests EnterBowZoomBreath (96), sets camera.bowZoomedIn, and
// makes a later BowZoomStop request ExitBowZoomBreath (97), even at full stamina.
// Do not mute dialogue globally or overwrite the camera flag. Let real native
// zoom-stop events unwind any pre-existing vanilla state normally.
namespace hazeADS::nativeZoom {
using Handler=bool(*)(RE::AnimHandler*,RE::Actor&,const RE::BSFixedString&);
inline Handler original=nullptr;
inline std::atomic_uint suppressed=0;
inline bool installed=false;
inline bool start(RE::AnimHandler* self,RE::Actor& actor,const RE::BSFixedString& event){
    auto camera=RE::PlayerCamera::GetSingleton();
    const bool player=&actor==RE::PlayerCharacter::GetSingleton();
    const auto context=contextWeapon.load(std::memory_order_acquire);
    auto object=player&&context?actor.GetEquippedObject(false):nullptr;
    const unsigned view=camera&&camera->currentState?static_cast<unsigned>(camera->currentState->id):~0u;
    if(suppressNativeZoom(player,view,context,object?object->GetFormID():0)){
        const auto count=suppressed.fetch_add(1,std::memory_order_relaxed);
        if(count<12)HAZE_DIAG_INFO("Haze native BowZoomStart bypassed weapon={:08X} ADS={} nativeZoomFlag={}; Haze ADS owns zoom, vanilla zoom breath not requested",
            context,isAiming(context),camera->GetRuntimeData2().bowZoomedIn);
        return true;
    }
    return original(self,actor,event);
}
inline void install(){
    if(installed)return;
    REL::Relocation<std::uintptr_t> table{RE::VTABLE_BowZoomStartHandler[0]};
    const auto actual=*reinterpret_cast<std::uintptr_t*>(table.address()+hazeRuntime::slot::handlerProcess*sizeof(void*));
#ifdef HAZE_BUILD_SE1597
    // (1.5.97 trial support): no 1.5.97 executable capture exists. Hook only an unhooked engine handler
    // (slot still inside SkyrimSE.exe .text) and always chain to it; another DLL's hook is left in place.
    const auto text=REL::Module::get().segment(REL::Segment::textx);
    if(actual<text.address()||actual>=text.address()+text.size()){
        SKSE::log::warn("Haze native bow zoom isolation skipped: 1.5.97 handler already redirected; no existing hook replaced");return;
    }
#else
#ifdef HAZE_BUILD_AE17104
    const auto expected=REL::Relocation<std::uintptr_t>{REL::ID(hazeRuntime::bowZoomStartID)}.address();
#else
    // Verified in the preserved 1.6.1170 executable capture, not an SE guess.
    const auto expected=REL::Module::get().base()+0x7B93D0;
#endif
    constexpr std::array<unsigned char,6> signature{0x40,0x53,0x48,0x83,0xEC,0x30};
    if(actual!=expected||std::memcmp(reinterpret_cast<const void*>(actual),signature.data(),signature.size())){
        SKSE::log::warn("Haze native bow zoom isolation skipped: {} handler changed; no existing hook replaced",hazeRuntime::label);return;
    }
#endif
    original=reinterpret_cast<Handler>(table.write_vfunc(hazeRuntime::slot::handlerProcess,start));installed=true;
    SKSE::log::info("Haze native bow zoom isolation installed: exact player Haze ADS context in first/third person; unrelated bows/NPCs/zoom stop unchanged");
}
}
