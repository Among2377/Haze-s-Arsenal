#pragma once
#include "DiagSwitch.h"
#include "BoltOriginPolicy.h"
#include <intrin.h>

namespace hazeCrosshair::boltOrigin {
using Point=hazeBoltOriginPolicy::Point;
using FindNode=RE::NiAVObject*(*)(void*,const RE::Actor*);
using Translate=hazeBoltOriginPolicy::Translate<RE::Actor>;
inline FindNode originalFind=nullptr;
inline Translate originalTranslate=nullptr;
struct Diagnostic {
 unsigned weapon=0;
 Point actual{},priorNode{};
 bool priorValid=false;
 std::uintptr_t findIdentity=0; // Diagnostic only; Translate's RCX is unspecified.
};
// Coordinates only, on the game's main thread. Never retain a scene node,
// actor pointer, render object or borrowed return buffer between callbacks.
inline thread_local Diagnostic diagnostic;
inline thread_local hazeBoltOriginPolicy::Packet originPacket;
inline unsigned uiLogs=0;
inline std::atomic_uint flightLogs=0;
inline std::atomic_uint64_t findCalls=0,translateCalls=0,scopeRejects=0,packetRejects=0,alignedCalls=0;
inline std::atomic_uint diagnosticFlags=0,stageLogs=0;
inline bool mainThread(){
 auto main=RE::Main::GetSingleton();return main&&main->threadID==GetCurrentThreadId();
}
inline void stage(unsigned reason,const char* name,const RE::Actor* actor,void* firstArgument=nullptr,std::uintptr_t caller=0){
 // One sample per distinct stage/failure, with a total cap of 16. Counters
 // still distinguish an installed but unused hook from a rejected transfer.
 const unsigned bit=1u<<reason;
 if(diagnosticFlags.fetch_or(bit,std::memory_order_relaxed)&bit)return;
 const auto n=stageLogs.fetch_add(1,std::memory_order_relaxed);if(n>=16)return;
 auto main=RE::Main::GetSingleton();
 HAZE_SC_DIAG_INFO("BoltOrigin stage sample={} stage={} actorIsPlayer={} thread={} mainThread={} firstArgument={:X} caller={:X} findCalls={} translateCalls={} scopeRejects={} packetRejects={} alignedCalls={}",
  n+1,name,actor&&actor==RE::PlayerCharacter::GetSingleton(),GetCurrentThreadId(),main?main->threadID:0,
  reinterpret_cast<std::uintptr_t>(firstArgument),caller,findCalls.load(),translateCalls.load(),scopeRejects.load(),packetRejects.load(),alignedCalls.load());
}
inline RE::TESObjectWEAP* reject(unsigned reason,const char* name,const RE::Actor* actor){
 scopeRejects.fetch_add(1,std::memory_order_relaxed);stage(reason,name,actor);return nullptr;
}
inline RE::TESObjectWEAP* selected(const RE::Actor* actor){
 if(!originHooksReady.load(std::memory_order_acquire))return reject(2,"scope-unpaired",actor);
 if(!mainThread())return reject(3,"scope-thread",actor);
 if(!actor||actor!=RE::PlayerCharacter::GetSingleton())return reject(4,"scope-actor",actor);
 auto object=actor->GetEquippedObject(false);
 auto gun=object?object->As<RE::TESObjectWEAP>():nullptr;
 if(!gun)return reject(5,"scope-no-gun",actor);
 if(!boltTrajectory(gun))return reject(6,"scope-not-3D-ADS",actor);
 if(!gameplay())return reject(7,"scope-not-gameplay",actor);
 return gun;
}
inline RE::NiAVObject* findNode(void* self,const RE::Actor* actor){
 findCalls.fetch_add(1,std::memory_order_relaxed);
 stage(0,"find-entry",actor,self,reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
 originPacket.clear();diagnostic={}; // Including unrelated and failed queries.
 auto gun=selected(actor);if(!gun)return originalFind(self,actor);
 auto process=actor->GetActorRuntimeData().currentProcess;
 // Exact Weapon.Fire crossbow route in 1.6.1170: vfunc 0x80 (current biped),
 // then AIProcess::GetMagicNode. GetBiped2 and loadedData3D are different APIs.
 auto biped=actor->GetCurrentBiped();
 if(!process||!process->middleHigh||!biped||!biped->root){stage(8,"find-biped-unavailable",actor);return originalFind(self,actor);}
 auto node=process->GetMagicNode(biped);
 auto point=node?hazeBoltOriginPolicy::copied(&node->world.translate):std::nullopt;
 if(!point){stage(9,"find-RMagic-unavailable",actor);return originalFind(self,actor);}
 // This direct call's RCX is a real Manager instance. The subsequent private
 // Translate method never uses this, and its optimized caller DOES NOT reload
 // RCX. Do not carry or compare that unspecified register as a pairing token.
 originPacket.arm(gun->GetFormID(),*point);
 if(uiLogs<8){
  diagnostic={gun->GetFormID(),*point,{},false,reinterpret_cast<std::uintptr_t>(self)};
  auto prior=originalFind(self,actor);
  if(auto old=prior?hazeBoltOriginPolicy::copied(&prior->world.translate):std::nullopt){
   diagnostic.priorNode=*old;diagnostic.priorValid=true;
  }
 }
 // Borrow the actor-owned node only for SmoothCam's immediately following
 // coordinate copy. No fake scene node, transform write or native shot change.
 return node;
}
inline Point* translate(void* self,Point* out,const RE::Actor* actor,const void* rotation,const void* firePosition){
 translateCalls.fetch_add(1,std::memory_order_relaxed);
 stage(1,"translate-entry",actor,self,reinterpret_cast<std::uintptr_t>(_ReturnAddress()));
 auto gun=selected(actor);
 auto point=originPacket.consume(gun?gun->GetFormID():0,firePosition);
 if(!out||!point){
  packetRejects.fetch_add(1,std::memory_order_relaxed);stage(10,"translate-unmatched-packet",actor);
  return originalTranslate(self,out,actor,rotation,firePosition);
 }
 alignedCalls.fetch_add(1,std::memory_order_relaxed);
 // Engine PlayerCharacter::Unk_A0's third-person branch preserves this
 // RMagic position; its generic helper computes angles only. The historical
 // camera-yaw translation must not rotate a second, virtual source around it.
 if(uiLogs<8){
  Point legacy;
  const void* prior=diagnostic.weapon==gun->GetFormID()&&diagnostic.priorValid?
      static_cast<const void*>(&diagnostic.priorNode):firePosition;
  originalTranslate(self,&legacy,actor,rotation,prior);
  float angles[2]{};if(rotation)std::memcpy(angles,rotation,sizeof(angles));
  ++uiLogs;
  HAZE_SC_DIAG_INFO("BoltOrigin UI sample={} weapon={:08X} sneak={} actualRMagic=({:.4f},{:.4f},{:.4f}) legacyArrowTranslated=({:.4f},{:.4f},{:.4f}) correction=({:.4f},{:.4f},{:.4f}) playerYaw={:.6f} cameraYaw={:.6f} findManager={:X} translateUnusedRCX={:X}",
   uiLogs,gun->GetFormID(),actor->IsSneaking(),point->x,point->y,point->z,
   legacy.x,legacy.y,legacy.z,point->x-legacy.x,point->y-legacy.y,point->z-legacy.z,actor->GetAngleZ(),angles[1],diagnostic.findIdentity,reinterpret_cast<std::uintptr_t>(self));
 }
 hazeBoltOriginPolicy::write(out,*point);return out;
}
inline void traceFlight(RE::Projectile* projectile){
 if(!projectile||flightLogs.load(std::memory_order_relaxed)>=8)return;
 const auto n=flightLogs.fetch_add(1,std::memory_order_relaxed);if(n>=8)return;
 const auto& runtime=projectile->GetProjectileRuntimeData();
 const auto position=projectile->GetPosition();const auto velocity=runtime.linearVelocity;
 HAZE_SC_DIAG_INFO("BoltOrigin flight sample={} projectile={:08X} weapon={:08X} position=({:.4f},{:.4f},{:.4f}) velocity=({:.4f},{:.4f},{:.4f}) power={:.6f} speedMult={:.6f} findCalls={} translateCalls={} scopeRejects={} packetRejects={} alignedCalls={}",
  n+1,projectile->GetFormID(),runtime.weaponSource?runtime.weaponSource->GetFormID():0,
  position.x,position.y,position.z,velocity.x,velocity.y,velocity.z,runtime.power,runtime.speedMult,
  findCalls.load(),translateCalls.load(),scopeRejects.load(),packetRejects.load(),alignedCalls.load());
}
inline bool install(std::uintptr_t base){
#ifdef HAZE_BUILD_SE1597
 SKSE::log::warn("Bolt prediction origin ABI is AE-only; SE 3D awaits the matching origin port");return false;
#else
 auto find=reinterpret_cast<void*>(base+hazeSmoothRuntime::findArrowNode);
 auto move=reinterpret_cast<void*>(base+hazeSmoothRuntime::translateFirePosition);
 constexpr unsigned char findSignature[]{0x48,0x89,0x5C,0x24,0x08,0x48,0x89,0x6C,0x24,0x18,0x48,0x89,0x74,0x24,0x20};
 constexpr unsigned char moveSignature[]{0x48,0x8B,0xC4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x48,0x89,0x48,0x08};
 if(std::memcmp(find,findSignature,sizeof(findSignature))||std::memcmp(move,moveSignature,sizeof(moveSignature))){
  SKSE::log::warn("Bolt prediction origin pair unavailable: supported entry bytes changed");return false;
 }
 if(MH_CreateHook(find,reinterpret_cast<void*>(findNode),reinterpret_cast<void**>(&originalFind))!=MH_OK)return false;
 if(MH_CreateHook(move,reinterpret_cast<void*>(translate),reinterpret_cast<void**>(&originalTranslate))!=MH_OK){
  MH_RemoveHook(find);originalFind=nullptr;return false;
 }
 // Neither callback changes behavior until both hooks are enabled. A partial
 // install rolls back; only the complete pair can authorize legacy 3D shots.
 if(MH_EnableHook(move)!=MH_OK){MH_RemoveHook(move);MH_RemoveHook(find);originalFind=nullptr;originalTranslate=nullptr;return false;}
 if(MH_EnableHook(find)!=MH_OK){
  MH_DisableHook(move);MH_RemoveHook(move);MH_RemoveHook(find);originalFind=nullptr;originalTranslate=nullptr;return false;
 }
 originHooksReady.store(true,std::memory_order_release);
 SKSE::log::info("Bolt 3D prediction origin pair ready: current-biped RMagic, no virtual camera-yaw origin; native launch/flight unchanged, diagnostics limited to eight UI/eight flight samples");
 return true;
#endif
}
}
