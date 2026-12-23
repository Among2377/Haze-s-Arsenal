#pragma once
#include "BoltTargetPolicy.h"
#include <chrono>
#include <mutex>

namespace hazeCrosshair::boltTarget {
using SetPosition=void(*)(void*,const float*);
inline SetPosition originalSetPosition=nullptr;
inline std::mutex lock;
inline hazeBoltTarget::Sample sample;
inline std::atomic_bool hookReady=false;
inline double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
inline void clear(){std::scoped_lock guard(lock);sample.clear();}
inline void setPosition(void* self,const float* position){
 originalSetPosition(self,position);
 // The verified function is the world-crosshair setter, not the HUD/2D
 // position setter. Observe its game-unit target; never change its argument.
 auto player=RE::PlayerCharacter::GetSingleton();
 auto equipped=player?player->GetEquippedObject(false):nullptr;
 auto gun=equipped?equipped->As<RE::TESObjectWEAP>():nullptr;
 if(targetBridgeReady&&position&&gun&&boltTrajectory(gun)){
  const hazeBoltTarget::Point target{position[0],position[1],position[2]};
  std::scoped_lock guard(lock);sample.set(gun->GetFormID(),target,now());
 }else clear();
}
inline bool get(RE::TESObjectWEAP* gun,RE::NiPoint3* out){
 if(!out||!gun||!targetBridgeReady||!hookReady||!boltTrajectory(gun))return false;
 std::optional<hazeBoltTarget::Point> target;
 {std::scoped_lock guard(lock);target=sample.get(gun->GetFormID(),now());}
 if(!target)return false;
 *out={target->x,target->y,target->z};return true;
}
inline bool install(std::uintptr_t base){
#ifdef HAZE_BUILD_SE1597
 return false; // Port this exact private ABI only when the SE build is requested.
#else
 // Entire supported DLL SHA256 has already been checked by the caller.
 // PDB: Crosshair::Base::SetPosition at RVA 0x25480. It copies a vec4 into
 // self+0x60 and marks the transform dirty at self+0x90; no retained pointer.
 auto entry=reinterpret_cast<void*>(base+hazeSmoothRuntime::setWorldPosition);
 constexpr unsigned char bytes[]{0x0F,0x28,0x02,0x0F,0x11,0x41,0x60,0xC6,0x81,0x90,0x00,0x00,0x00,0x01,0xC3};
 if(std::memcmp(entry,bytes,sizeof(bytes))){SKSE::log::warn("Bolt world target unavailable: verified SetPosition entry changed");return false;}
 if(MH_CreateHook(entry,reinterpret_cast<void*>(setPosition),reinterpret_cast<void**>(&originalSetPosition))!=MH_OK){
  SKSE::log::warn("Bolt world target unavailable: SetPosition hook owned or unavailable");return false;
 }
 if(MH_EnableHook(entry)!=MH_OK){MH_RemoveHook(entry);originalSetPosition=nullptr;return false;}
 hookReady=true;
 SKSE::log::info("Bolt world reticle target bridge installed; current weapon, finite values, age <=250 ms; original draw/physics unchanged");
 return true;
#endif
}
}
