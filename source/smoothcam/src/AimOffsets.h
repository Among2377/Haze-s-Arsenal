#pragma once
#include "DiagSwitch.h"
#include <atomic>
#include <bit>
#include <cstddef>
#include <cstring>
// Exact SmoothCam AE/SSE DLL/PDB boundary. The composite offset function has
// inlined its individual FOV/forward getters and returns through RDX, not XMM0.
// Change only that caller-owned result; never edit a preset or camera state.
namespace hazeCrosshair::aimOffsets {
using Query=AimOffsetVector*(*)(const void*,AimOffsetVector*,const RE::Actor*);
using Group=const void*(*)(const void*,std::uint8_t);
using Scalar=float(*)(const void*,const RE::Actor*,const void*);
using Running=bool(*)(const RE::Actor*);
inline Query original=nullptr;
inline Group groupFor=nullptr;
inline Scalar ordinaryZoom=nullptr,ordinaryFOV=nullptr;
inline Running isRunning=nullptr;
inline const hazeSmoothRuntime::Profile* activeProfile=nullptr;
inline bool installed=false;
inline std::atomic_uint reports=0;
inline ADSOffsetLease adsOffset;

// Called only when SmoothCam has already classified the actor as Aiming; all
// earlier furniture/mount/transformation cases are thus excluded. Reproduce
// its remaining movement selection without calling its state-changing updater.
inline std::uint8_t ordinaryAction(const RE::Actor* actor){
 const auto* state=actor->AsActorState();
 const auto bits=std::bit_cast<std::uint32_t>(state->actorState1);
 if(bits&0x200)return 4; // Sneaking
 if(bits&0x400)return 5; // Swimming
 const bool moved=(bits&3)&&(bits&0xC); // exact supported DLL classifier
 if(moved&&(bits&0x100))return 3;
 const bool running=isRunning(actor);
 if(moved&&((bits&0x40)||((bits&0x80)&&!running)))return 1;
 return running?2:0;
}
inline AimOffsetVector* query(const void* self,AimOffsetVector* out,const RE::Actor* actor){
 auto result=original(self,out,actor);
 // SmoothCam owns these live objects for the duration of its synchronous
 // query. Private layout access is enabled only after exact DLL and byte gates.
 if(result!=out||!self||!out||!actor||!session||!mainBridge||!smooth){adsOffset.reset();return result;}
 auto p=RE::PlayerCharacter::GetSingleton();
 if(actor!=p||p->IsDead()||p->IsOnMount()){adsOffset.reset();return result;}
 auto camera=RE::PlayerCamera::GetSingleton();
 if(!camera||!camera->currentState||camera->currentState->id!=RE::CameraState::kThirdPerson){adsOffset.reset();return result;}
 if(camera->cameraTarget&&camera->cameraTarget.get().get()!=p){adsOffset.reset();return result;}
 const auto object=p->GetEquippedObject(false);
 const auto gun=object?object->As<RE::TESObjectWEAP>():nullptr;
 if(!local(gun)){adsOffset.reset();return result;}
 const bool aiming=adsActive&&adsActive(gun->GetFormID());
 AimOffsetVector current;std::memcpy(&current,out,sizeof(current));
 if(adsOffset.update(p->IsWeaponDrawn()&&smooth->IsCameraEnabled()&&smooth->GetCameraOwner()==SKSE::PluginHandle(-1),aiming,gun->GetFormID(),current)){
  // Preserve the pre-ADS local camera offset, not world position; normal camera
  // following and obstruction collision still run. Final FOV bridge zooms it.
  std::memcpy(out,&current,sizeof(current));return result;
 }
 const auto bytes=static_cast<const std::byte*>(self);
 const void *owner=nullptr,*config=nullptr;
 std::memcpy(&owner,bytes+0x10,sizeof(owner));
 std::memcpy(&config,bytes+0x28,sizeof(config));
 if(!owner||!config)return result;
 std::uint8_t action=0;bool custom=false;
 std::memcpy(&action,static_cast<const std::byte*>(owner)+0x9A,sizeof(action));
 std::memcpy(&custom,static_cast<const std::byte*>(config)+activeProfile->customOffsetFlag,sizeof(custom));
 if(!useOrdinaryAimOffsets(session.load(),true,true,p->IsWeaponDrawn(),true,
     smooth->IsCameraEnabled(),smooth->GetCameraOwner()==SKSE::PluginHandle(-1),custom,action))return result;
 const auto normal=ordinaryAction(actor);
 const auto groups=activeProfile->ordinaryGroups;
 const auto group=groupFor?groupFor(self,normal):
     (normal<groups.size()?static_cast<const std::byte*>(config)+groups[normal]:nullptr);
 if(!group)return result;
 const auto zoom=ordinaryZoom(self,actor,group),fov=ordinaryFOV(self,actor,group);
 AimOffsetVector values;
 std::memcpy(&values,out,sizeof(values)); // No alignment/aliasing assumption about glm's caller buffer.
 const auto previousZoom=values.zoom,previousFOV=values.fov;
 if(replaceAimOffsets(values,zoom,fov)){
  auto output=reinterpret_cast<std::byte*>(out);
  std::memcpy(output+offsetof(AimOffsetVector,zoom),&values.zoom,sizeof(float));
  std::memcpy(output+offsetof(AimOffsetVector,fov),&values.fov,sizeof(float));
  if(reports.load(std::memory_order_relaxed)<4&&reports.fetch_add(1,std::memory_order_relaxed)<4)
   HAZE_SC_DIAG_INFO("Haze bow-aim offset bypass weapon={:08X} ordinaryState={} zoom={:.3f}->{:.3f} FOV={:.3f}->{:.3f}; side/height unchanged",
       gun->GetFormID(),normal,previousZoom,zoom,previousFOV,fov);
 }
 return result;
}
inline void install(std::uintptr_t base,const hazeSmoothRuntime::Profile& profile){
 if(installed||!mainBridge||!smooth)return;
 // Exact DLL fingerprint is checked by Plugin.cpp before this function.
 // Validate each private function we call; a preceding foreign hook means
 // retaining the original behaviour rather than replacing that hook.
 const auto offset=profile.aimOffsetQuery.checked(base);
 const auto group=profile.offsetGroup.checked(base);
 const auto zoom=profile.ordinaryZoom.checked(base);
 const auto fov=profile.ordinaryFOV.checked(base);
 const auto running=profile.isRunning.checked(base);
 if(!offset||!zoom||!fov||!running||(!group&&(profile.offsetGroup.rva||profile.ordinaryGroups.size()!=6))){
  SKSE::log::warn("Haze bow-aim offset bypass skipped: supported SmoothCam entry changed; no existing hook replaced");return;
 }
 activeProfile=&profile;
 groupFor=reinterpret_cast<Group>(group);
 ordinaryZoom=reinterpret_cast<Scalar>(zoom);
 ordinaryFOV=reinterpret_cast<Scalar>(fov);
 isRunning=reinterpret_cast<Running>(running);
 auto status=MH_CreateHook(offset,reinterpret_cast<void*>(query),reinterpret_cast<void**>(&original));
 if(status!=MH_OK){SKSE::log::warn("Haze bow-aim offset query hook create failed {}",int(status));return;}
 status=MH_EnableHook(offset);
 if(status!=MH_OK){MH_RemoveHook(offset);original=nullptr;SKSE::log::warn("Haze bow-aim offset query hook enable failed {}",int(status));return;}
 installed=true;
 SKSE::log::info("Haze bow-aim FOV/Zoom bypass installed: player TPS registered guns only; ordinary standing/movement/sneak offsets retained; pre-ADS side/height/distance retained during ADS");
}
}
