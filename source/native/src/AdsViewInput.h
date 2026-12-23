#pragma once
#include "AdsViewInputPolicy.h"
#include <atomic>
namespace hazeADS::viewInput {
inline std::atomic_bool locked=false;
inline std::array<ViewInputFence,3> fences;
using Fn=void(*)(RE::PlayerInputHandler*,RE::ButtonEvent*,RE::PlayerControlsData*);
inline REL::Relocation<Fn> originalPOV,originalFirst,originalThird;
inline bool installed=false;
inline bool consume(unsigned receiver,RE::ButtonEvent* event){
 if(!event)return false;
 const auto key=(std::uint64_t(static_cast<unsigned>(event->GetDevice()))<<32)|event->GetIDCode();
 return fences[receiver].consume(locked.load(std::memory_order_acquire),event->QUserEvent().c_str(),key,event->IsDown(),event->IsUp());
}
inline void pov(RE::PlayerInputHandler* self,RE::ButtonEvent* event,RE::PlayerControlsData* data){if(!consume(0,event))originalPOV(self,event,data);}
inline void first(RE::PlayerInputHandler* self,RE::ButtonEvent* event,RE::PlayerControlsData* data){if(!consume(1,event))originalFirst(self,event,data);}
inline void third(RE::PlayerInputHandler* self,RE::ButtonEvent* event,RE::PlayerControlsData* data){if(!consume(2,event))originalThird(self,event,data);}
inline void reset(){locked.store(false,std::memory_order_release);for(auto& f:fences)f.reset();}
inline void install(){
 if(installed)return;
 // Same SE/AE1170 slots used by TDM's POV and camera input hooks. Chain all
 // existing hooks; only POV/zoom gestures are fenced during Haze ADS.
 REL::Relocation<std::uintptr_t> p{RE::VTABLE_TogglePOVHandler[0]},f{RE::VTABLE_FirstPersonState[1]},t{RE::VTABLE_ThirdPersonState[1]};
 originalPOV=p.write_vfunc(hazeRuntime::slot::cameraButton,pov);
 originalFirst=f.write_vfunc(hazeRuntime::slot::cameraButton,first);
 originalThird=t.write_vfunc(hazeRuntime::slot::cameraButton,third);
 installed=true;SKSE::log::info("Haze ADS POV fence installed: TogglePOV + first/third camera buttons; key/wheel/gamepad, original chains retained");
}
}
