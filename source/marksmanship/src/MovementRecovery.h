#pragma once
#include "../../native/src/DiagLog.h"   // HAZE_DIAG_INFO
#include "MovementPolicy.h"
#include "../../shared/AdsState.h"
// Vanilla Ranger reference: Skyrim.esm 00058F63 -> bPerkQuickShot;
// NPCBowDrawn -> NPCBowDrawnQuickShot. Interpolate the engine's per-call
// movement data instead of altering shared MOVT records or SpeedMult.
namespace hazeSkill::movement {
using Query = bool(*)(RE::Actor*,RE::Movement::TypeData*);
inline Query original=nullptr;
inline RE::BGSMovementType *ranger=nullptr,*sneaking=nullptr;
inline std::atomic<float> recovery=0,observed=0,returned=0;
inline std::atomic<unsigned> calls=0,adjusted=0;
inline std::atomic_bool crouched=false;
// Published at action boundaries and before the player update. Reload/cycle
// ownership always wins over firing/aiming; no graph quick-shot flags are set.
inline std::atomic_bool fireReady=false;
inline RE::FormID activeWeapon=0;
inline unsigned activePerk=0,activeRank=0;
inline bool installed=false;
inline REL::Relocation<float(*)(const RE::ActorValueOwner*,RE::ActorValue)> originalValue;
inline std::atomic_uint adsQueries=0;
inline bool adsInstalled=false;
inline float effectiveValue(const RE::ActorValueOwner* self,RE::ActorValue av){
    const float value=originalValue(self,av);
    if((av!=RE::ActorValue::kSpeedMult&&av!=RE::ActorValue::kStaminaRateMult)||!hazeADS::aimedWeapon.load(std::memory_order_acquire))return value;
    auto player=RE::PlayerCharacter::GetSingleton();
    if(!player||self!=player->AsActorValueOwner())return value;
    if(av==RE::ActorValue::kStaminaRateMult)return 0.f; // only natural recovery; potion/effect restoration stays intact
    ++adsQueries;
    // SMG Mastery scales the ADS penalty itself; 1 for other guns.
    return adsSpeedValue(value,true,hazeADS::movementReduction.load(std::memory_order_relaxed)*hazeSkill::adsMovementPenaltyScale.load(std::memory_order_relaxed));
}
inline void installAds(){
    // was pinned to 1.6.1170, so 1.5.97 had no ADS slowdown/stamina stop.
    if(adsInstalled||REL::Module::get().version()!=hazeRuntime::version)return;
    // CommonLib's typed ActorValueOwner secondary vtable (Actor + 0xB0 on SE, 0xB8 on AE; same base order).
    // Both the MOVT resolver and the direct run/walk getters read effective AV
    // through virtual slot 1. No base/modifier/save value is written.
    REL::Relocation<std::uintptr_t> table{RE::VTABLE_PlayerCharacter[5]};
    originalValue=table.write_vfunc(hazeRuntime::slot::actorValue,effectiveValue);adsInstalled=true;
    SKSE::log::info("ADS effective movement speed query installed (transient {:.2f} multiplier)",adsMovementMultiplier);
}
inline bool currentMovement(RE::Actor* actor,RE::Movement::TypeData* data){
    const bool result=original(actor,data);
    if(!result||!data||actor!=RE::PlayerCharacter::GetSingleton())return result;
    const bool firing=fireReady.load(std::memory_order_acquire);
    const float fraction=firing?1.f:recovery.load(std::memory_order_acquire);
    // SSMT and other movement selection fixes already ran inside original().
    // Reload recovery applies only to the vanilla ranged movement profile.
    // An absent reference affects this perk branch, never the ADS slowdown.
    if(fraction>0){
        ++calls;
        auto reference=actor->IsSneaking()?sneaking:ranger;
        if(data->typeName=="NPCBowDrawn"&&reference){
            RE::Movement::TypeData ready{};
            // Both profiles: verified bool(Actor*,BGSMovementType*,TypeData*).
            // Resolve current race/speed/encumbrance values, never a saved AV.
            static REL::Relocation<bool(*)(RE::Actor*,RE::BGSMovementType*,RE::Movement::TypeData*)> resolve{REL::ID(hazeRuntime::movementResolveID)};
            if(resolve(actor,reference,&ready)){
                observed=data->defaultData.speeds[2][1];
                restoreMovementSpeeds(data->defaultData.speeds,ready.defaultData.speeds,fraction);
                returned=data->defaultData.speeds[2][1];++adjusted;
            }
        }
    }
    // The engine movement-data consumer uses this NPCBowDrawn profile for
    // ranged fire. Direct race walk/run getters already use the normal profile.
    // Both retain their existing SpeedMult, encumbrance and ADS factor.
    // ADS is applied once at the player's effective SpeedMult query instead.
    // GetRunSpeed/GetWalkSpeed can bypass this MOVT query entirely.
    return result;
}
inline MovementProbeGate firingProbe;
inline void observeFiringMovement(float dt,RE::TESObjectWEAP* gun,bool primary,bool loading,unsigned shots){
    // Read the same already-verified MOVT query on the player update thread.
    // At most 24 settled-state samples per process; no graph/AV/record writes.
    auto p=RE::PlayerCharacter::GetSingleton();
    const bool ads=hazeADS::aimedWeapon.load(std::memory_order_acquire)!=0;
    const bool sneak=p&&p->IsSneaking();
    const unsigned flags=(ads?1u:0u)|(primary?2u:0u)|(loading?4u:0u)|(sneak?8u:0u);
    if(!firingProbe.advance(dt,gun?gun->GetFormID():0,flags)||!p||!installed||!original)return;
    RE::Movement::TypeData data{};
    const bool resolved=currentMovement(p,&data);
    const float effective=p->GetActorValue(RE::ActorValue::kSpeedMult);
    const float beforeADS=adsInstalled?originalValue(p->AsActorValueOwner(),RE::ActorValue::kSpeedMult):effective;
    HAZE_DIAG_INFO("Haze firing movement sample={}/24 weapon={:08X} ads={} primaryHeld={} loading={} sneak={} shots={} attack={} MOVT={} resolved={} forwardRun={:.3f} sideRun={:.3f} SpeedMultBeforeHaze={:.3f} effectiveSpeedMult={:.3f}; read-only observation",
        firingProbe.samples,gun->GetFormID(),ads,primary,loading,sneak,shots,static_cast<unsigned>(p->GetAttackState()),
        resolved?data.typeName.c_str():"unavailable",resolved,data.defaultData.speeds[2][1],data.defaultData.speeds[0][1],beforeADS,effective);
}
inline void report(const char* reason){
    HAZE_DIAG_INFO("Haze reload movement {}: vanilla MOVT installed={} weapon={:08X} perk={} rank={} recovery={:.2f} sneak={} queries={} adjusted={} forwardRun={:.3f}->{:.3f}",
        reason,installed,activeWeapon,activePerk,activeRank,recovery.load(),crouched.load(),calls.load(),adjusted.load(),observed.load(),returned.load());
}
inline void clear(){
    const bool wasActive=recovery.load()>0;
    if(wasActive)report("finished");
    recovery.store(0,std::memory_order_release);activeWeapon=0;activePerk=activeRank=0;
}
inline void install(){
    installAds();
    if(installed)return;
    // Only the runtime whose ABI/call chain was independently checked.
    if(REL::Module::get().version()!=hazeRuntime::version){
        SKSE::log::error("Haze movement: unsupported runtime; no speculative hook installed");return;
    }
    ranger=RE::TESForm::LookupByID<RE::BGSMovementType>(0xEF542);
    sneaking=RE::TESForm::LookupByID<RE::BGSMovementType>(0x3580B);
    if(!ranger||!sneaking)SKSE::log::warn("Haze movement: optional reload recovery reference missing; ADS slowdown remains available");
    REL::Relocation<std::uintptr_t> address{REL::ID(hazeRuntime::movementQueryID)};
    // Keep the inner SSMT lookup call intact; hook the outer data query.
    auto status=MH_Initialize();if(status!=MH_OK&&status!=MH_ERROR_ALREADY_INITIALIZED)return;
    auto entry=reinterpret_cast<void*>(address.address());
    status=MH_CreateHook(entry,reinterpret_cast<void*>(&currentMovement),reinterpret_cast<void**>(&original));
    if(status==MH_OK){status=MH_EnableHook(entry);if(status!=MH_OK){MH_RemoveHook(entry);original=nullptr;}}
    installed=status==MH_OK;
    SKSE::log::info("Haze reload/ADS movement hook installed={} status={}; gameplay verification pending",installed,static_cast<int>(status));
}
inline void update(RE::TESObjectWEAP* gun,bool reloading,bool cycling){
    auto p=RE::PlayerCharacter::GetSingleton();const auto cls=type(gun);
    const unsigned perk=cls==WeaponClass::assault?43:cls==WeaponClass::smg?36:cls==WeaponClass::pistol?103:cls==WeaponClass::dmr?171:cls==WeaponClass::sniper?169:cls==WeaponClass::shotgun?shotgun::shellShuffle:0;
    const auto owned=rank(perk);
    const float fraction=installed&&enabled()&&p&&gun&&p->IsWeaponDrawn()&&!p->IsDead()?movementRecovery(cls,reloading,cycling,owned):0;
    if(fraction<=0){clear();return;}
    const bool fresh=recovery.load()==0||activeWeapon!=gun->GetFormID();
    activeWeapon=gun->GetFormID();activePerk=perk;activeRank=owned;crouched=p->IsSneaking();
    if(fresh){calls=adjusted=0;observed=returned=0;}
    recovery.store(fraction,std::memory_order_release);
    if(fresh)report(cycling?"cycle started":"reload started");
}
}
