#pragma once
#include "NativeFirePolicy.h"
#include <array>
#include <cstring>
#include "RuntimeProfile.h"
#ifdef HAZE_BUILD_SE1597
#include "NativeFire1597Signatures.h"
#elif defined(HAZE_BUILD_AE17104)
#include "NativeFire17104Signatures.h"
#endif
namespace hazeNativeFire {
// Verified against the registered Weapon.Fire binding for the selected runtime.
// This calls the SAME engine callback as Papyrus, not a replacement projectile.
// The callback's scheduler gate must be false: only then is its return a receipt.
using FireFn=void(*)(RE::BSScript::Internal::VirtualMachine*,std::uint32_t,RE::TESObjectWEAP*,RE::TESObjectREFR*,RE::TESAmmo*);
using DeferFn=bool(*)();
inline FireFn engineFire=nullptr;
inline DeferFn mustDefer=nullptr;
inline RE::BSTSmartPointer<RE::BSScript::ObjectTypeInfo> weaponType;
inline bool verified=false;
inline std::uint64_t direct=0,fallback=0,contextFallback=0;
#ifdef HAZE_BUILD_SE1597
using hazeNativeFireSE::fireSignature;
using hazeNativeFireSE::deferSignature;
#elif defined(HAZE_BUILD_AE17104)
using hazeNativeFireAE17104::fireSignature;
using hazeNativeFireAE17104::deferSignature;
#else
inline constexpr unsigned char fireSignature[]={0x48, 0x89, 0x5c, 0x24, 0x08, 0x48, 0x89, 0x6c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x30, 0x49, 0x8b, 0xd9, 0x49, 0x8b, 0xf0, 0x8b, 0xea, 0x48, 0x8b, 0xf9, 0x4d, 0x85, 0xc9, 0x74, 0x5b, 0x48, 0x8b, 0xcb, 0xe8, 0xb4, 0x8e, 0x89, 0xff, 0x84, 0xc0, 0x74, 0x40, 0xe8, 0x9b, 0xc8, 0xc8, 0xff, 0x84, 0xc0, 0x74, 0x19, 0x4c, 0x8b, 0x4c, 0x24, 0x60, 0x4c, 0x8b, 0xc3, 0x48, 0x8b, 0x0d, 0x48, 0x3d, 0x75, 0x02, 0x48, 0x8b, 0xd6, 0xe8, 0x60, 0xf6, 0xc0, 0xff, 0xeb, 0x43, 0x4c, 0x8b, 0x44, 0x24, 0x60, 0x45, 0x33, 0xc9, 0x48, 0x8b, 0xd3, 0x48, 0xc7, 0x44, 0x24, 0x20, 0x00, 0x00, 0x00, 0x00, 0x48, 0x8b, 0xce, 0xe8, 0x12, 0x16, 0x84, 0xff, 0xeb, 0x25, 0x48, 0x8b, 0x07, 0x48, 0x8d, 0x15, 0xbe, 0xb4, 0xee, 0x00, 0x48, 0x8b, 0xcf, 0xeb, 0x0a, 0x48, 0x8b, 0x01, 0x48, 0x8d, 0x15, 0xdf, 0xb4, 0xee, 0x00, 0x41, 0xb9, 0x02, 0x00, 0x00, 0x00, 0x44, 0x8b, 0xc5, 0xff, 0x50, 0x10, 0x48, 0x8b, 0x5c, 0x24, 0x40, 0x48, 0x8b, 0x6c, 0x24, 0x48, 0x48, 0x8b, 0x74, 0x24, 0x50, 0x48, 0x83, 0xc4, 0x30, 0x5f, 0xc3};
inline constexpr unsigned char deferSignature[]={0x48, 0x83, 0xec, 0x28, 0xb9, 0x01, 0x00, 0x00, 0x00, 0xe8, 0x32, 0xa1, 0xf2, 0xff, 0x84, 0xc0, 0x74, 0x4a, 0x8b, 0x0d, 0x80, 0xe9, 0xf1, 0x02, 0x65, 0x48, 0x8b, 0x04, 0x25, 0x58, 0x00, 0x00, 0x00, 0xba, 0x88, 0x06, 0x00, 0x00, 0x48, 0x8b, 0x04, 0xc8, 0x48, 0x03, 0xd0, 0x8b, 0x02, 0x85, 0xc0, 0x75, 0x18, 0xb9, 0x01, 0x00, 0x00, 0x00, 0xf0, 0x0f, 0xc1, 0x0d, 0xc0, 0x1b, 0x94, 0x01, 0xff, 0xc1, 0xb8, 0x01, 0x00, 0x00, 0x00, 0xd3, 0xe0, 0x89, 0x02, 0xf7, 0xd0, 0x85, 0x05, 0x8d, 0x8f, 0xac, 0x02, 0x74, 0x07, 0xb0, 0x01, 0x48, 0x83, 0xc4, 0x28, 0xc3, 0x32, 0xc0, 0x48, 0x83, 0xc4, 0x28, 0xc3};
#endif
inline bool codeMatches(){
    return engineFire&&mustDefer&&std::memcmp(reinterpret_cast<const void*>(engineFire),fireSignature,sizeof(fireSignature))==0&&
        std::memcmp(reinterpret_cast<const void*>(mustDefer),deferSignature,sizeof(deferSignature))==0;
}
inline bool bindingMatches(){
    if(!weaponType||!weaponType->IsLinkedValid())return false;
    auto funcs=weaponType->GetMemberFuncIter();
    if(!funcs)return false;
    for(std::uint32_t i=0;i<weaponType->GetNumMemberFuncs();++i){
        auto fn=funcs[i].func.get();
        if(!fn||fn->GetName()!="Fire")continue;
        // An unknown/replaced native layout must never be reinterpreted.
        static const auto expected=REL::Relocation<std::uintptr_t>{REL::ID(hazeRuntime::bindingID)}.address();
        std::uintptr_t vtable=0;std::memcpy(&vtable,fn,sizeof(vtable));
        if(vtable!=expected||!fn->GetIsNative()||fn->GetIsStatic()||fn->GetParamCount()!=2)return false;
        FireFn stub=nullptr;std::memcpy(&stub,reinterpret_cast<const std::byte*>(fn)+0x50,sizeof(stub));
        return stub==engineFire;
    }
    return false;
}
inline void init(){
    verified=false;weaponType.reset();
    if(REL::Module::get().version()!=hazeRuntime::version){
        SKSE::log::info("Haze native fire: unverified runtime; Papyrus bridge retained");return;
    }
    engineFire=REL::Relocation<FireFn>{REL::ID(hazeRuntime::fireID)}.get();
    mustDefer=REL::Relocation<DeferFn>{REL::ID(hazeRuntime::deferID)}.get();
    auto vm=RE::BSScript::Internal::VirtualMachine::GetSingleton();
    verified=vm&&codeMatches()&&vm->GetScriptObjectType("Weapon",weaponType)&&bindingMatches();
    SKSE::log::info("Haze native fire: verified={} runtime={} entry={} scheduler={}; original Weapon.Fire retained",verified,hazeRuntime::label,hazeRuntime::fireID,hazeRuntime::deferID);
}
inline bool canInvoke(RE::Actor* actor){
    if(!verified)return false;
    auto main=RE::Main::GetSingleton();
    if(!main||main->threadID!=GetCurrentThreadId()){++contextFallback;return false;}
    if(!codeMatches()||!bindingMatches()){
        verified=false;SKSE::log::warn("Haze native fire: engine/binding changed; Papyrus bridge retained");return false;
    }
    const bool deferred=mustDefer();
    const bool ready=actor&&actor==RE::PlayerCharacter::GetSingleton()&&actor->Get3D()&&actor->GetParentCell();
    if(!ufg::canUseImmediateFire(verified,true,deferred,ready)){++contextFallback;return false;}
    return true;
}
inline void invoke(RE::TESObjectWEAP* gun,RE::Actor* actor,RE::TESAmmo* ammo){
    // Called only from the guarded player update, after magazine authorization.
    // No VM stack is created; stack ID 0 is used only by engine error reporting.
    ++direct;engineFire(RE::BSScript::Internal::VirtualMachine::GetSingleton(),0,gun,actor,ammo);
}
inline void report(){SKSE::log::info("Haze fire dispatch: verified={} immediate={} Papyrus={} contextFallback={}",verified,direct,fallback,contextFallback);}
}
