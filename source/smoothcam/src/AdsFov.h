#pragma once
#include "DiagSwitch.h"
#include <cmath>
// SmoothCam SetFOVOffset and engine field verified against matching official PDBs.
// Use its actual engine offset channel, not a competing worldFOV writer.
namespace hazeCrosshair::adsFov {
using SetOffset=void(*)(void*,float,bool);
using Factor=float(*)(std::uint32_t);
using Register=void(*)(bool(*)());
inline SetOffset original=nullptr;
inline Factor factor=nullptr;
inline float* offset=nullptr;
inline bool installed=false,owned=false;
inline float before=0,written=0;
inline unsigned reports=0;
inline bool available(){auto c=RE::PlayerCamera::GetSingleton();return installed&&session.load()&&c&&c->currentState&&c->currentState->id==RE::CameraState::kThirdPerson&&smooth&&smooth->IsCameraEnabled()&&smooth->GetCameraOwner()==SKSE::PluginHandle(-1);}
inline void set(void* self,float fov,bool force){
 // Remove only our last contribution when the engine has not reset it yet.
 if(owned&&std::isfinite(*offset)&&std::abs(*offset-written)<.001f)*offset=before;
 owned=false;
 original(self,fov,force);
 if(force||!available()||!factor)return;
 auto player=RE::PlayerCharacter::GetSingleton();auto camera=RE::PlayerCamera::GetSingleton();
 if(!player||player->IsDead()||player->IsOnMount()||!player->IsWeaponDrawn()||!camera||!camera->currentState||camera->currentState->id!=RE::CameraState::kThirdPerson)return;
 if(camera->cameraTarget&&camera->cameraTarget.get().get()!=player)return;
 const auto object=player->GetEquippedObject(false);const auto gun=object?object->As<RE::TESObjectWEAP>():nullptr;
 if(!local(gun))return;
 const float zoom=factor(gun->GetFormID()),base=camera->GetRuntimeData2().worldFOV;
 // fov is SmoothCam's ordinary interpolated offset. Exclude stale native bow
 // controller offsets while ADS is active, and never multiply our own result.
 float adjusted=0;
 if(!std::isfinite(*offset)||!adsFovOffset(base,fov,zoom,adjusted))return;
 before=*offset;written=adjusted;*offset=written;owned=true;
 const float desired=base+written;
 if(reports<8){++reports;HAZE_SC_DIAG_INFO("Haze ADS final FOV gun={:08X} zoom={:.3f} base={:.3f} ordinaryOffset={:.3f} target={:.3f} engineOffset={:.3f}",gun->GetFormID(),zoom,base,fov,desired,written);}
}
inline void install(std::uintptr_t base,const hazeSmoothRuntime::Profile& profile){
 auto main=GetModuleHandleW(L"UFGNative.dll");if(!main||installed)return;
 factor=reinterpret_cast<Factor>(GetProcAddress(main,"HazeADSZoomFactor"));
 auto bind=reinterpret_cast<Register>(GetProcAddress(main,"HazeRegisterADSZoomController"));
 if(!factor||!bind)return;
 auto entry=profile.setFOVOffset.checked(base);
 if(!entry){SKSE::log::warn("ADS FOV bridge skipped: SmoothCam SetFOVOffset entry changed");return;}
 std::uintptr_t offsets=0,address=0;
 if(!hazeMemory::read(reinterpret_cast<void*>(base+profile.offsetsGlobal),offsets)||
    !offsets||!hazeMemory::read(reinterpret_cast<void*>(offsets+profile.fovOffsetField),address)){
  SKSE::log::warn("ADS FOV bridge skipped: SmoothCam FOV pointer unavailable");return;
 }
 MEMORY_BASIC_INFORMATION region{};
 if(!address||!VirtualQuery(reinterpret_cast<void*>(address),&region,sizeof(region))||region.State!=MEM_COMMIT||(region.Protect&(PAGE_GUARD|PAGE_NOACCESS))||!(region.Protect&(PAGE_READWRITE|PAGE_WRITECOPY)))return;
 offset=reinterpret_cast<float*>(address);
 auto status=MH_CreateHook(entry,reinterpret_cast<void*>(set),reinterpret_cast<void**>(&original));if(status!=MH_OK)return;
 if(MH_EnableHook(entry)!=MH_OK){MH_RemoveHook(entry);original=nullptr;return;}
 installed=true;bind(available);
 SKSE::log::info("Haze ADS final FOV bridge installed; worldFOV lease delegated only while SmoothCam owns active TPS camera");
}
}
