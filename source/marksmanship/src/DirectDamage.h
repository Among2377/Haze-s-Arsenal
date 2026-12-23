#pragma once
#include "../../native/src/DiagLog.h"   // HAZE_DIAG_INFO
#include "DirectKillPolicy.h"
namespace hazeSkill {
// Lifetime is the actual HitData application or our separate direct-damage
// call, NOT the earlier collision. Delayed bleed/other attackers have no receipt.
inline void trackDirectDamage(RE::Actor* actor,WeaponClass cls,RE::FormID weapon){
    if(directDamage&&actor&&cls==WeaponClass::sniper)*directDamage={actor->GetFormID(),weapon,cls,false};
}
inline void(*originalKill)(RE::Actor*,RE::Actor*,float,bool,bool)=nullptr;
inline void onKill(RE::Actor* victim,RE::Actor* attacker,float damage,bool sendEvent,bool ragdoll){
    const bool playerKill=attacker==RE::PlayerCharacter::GetSingleton();
    const bool trace=enabled()&&victim&&playerKill&&directDamage&&directDamage->target;
    const auto observed=directDamage?*directDamage:DirectDamageReceipt{};
    const auto receipt=takeDirectKill(victim?victim->GetFormID():0,playerKill,enabled());
    const bool beforeDead=trace&&victim->IsDead();
    originalKill(victim,attacker,damage,sendEvent,ragdoll);
    if(trace)HAZE_DIAG_INFO("Haze kill attribution victim={:08X} scopedTarget={:08X} weapon={:08X} class={} consumed={} matched={} beforeDead={} afterDead={}",victim->GetFormID(),observed.target,observed.weapon,static_cast<unsigned>(observed.cls),observed.consumed,receipt.target!=0,beforeDead,victim->IsDead());
    // A confirmed live hit owns the receipt; the engine can already have set a
    // dying/dead flag on entry, or finish the death after KillImpl returns.
    // Verify the actual death on the queued game task, not on both hook edges.
    if(receipt.target){
        const auto handle=victim->GetHandle();const auto generation=sessionGeneration;
        SKSE::GetTaskInterface()->AddTask([handle,generation,receipt]{
            std::scoped_lock guard(mutex);auto actor=handle.get();
            if(generation==sessionGeneration&&actor&&actor->IsDead())kill(actor.get(),receipt.cls,receipt.weapon);
            else HAZE_DIAG_INFO("Haze kill reward skipped victim={:08X}: sameSession={} actorAvailable={} dead={}",receipt.target,generation==sessionGeneration,static_cast<bool>(actor),actor&&actor->IsDead());
        });
    }
}
inline void installDirectDamage(){
    if(!level||originalKill)return;
    REL::Relocation<std::uintptr_t> table{RE::VTABLE_Actor[0]};
    // CommonLib Actor::KillImpl virtual 10E (SE/AE). Detour the implementation
    // so both virtual and direct engine callers preserve the same attribution.
    auto entry=reinterpret_cast<void**>(table.address())[0x10E];
    auto status=MH_Initialize();if(status!=MH_OK&&status!=MH_ERROR_ALREADY_INITIALIZED)return;
    status=MH_CreateHook(entry,reinterpret_cast<void*>(&onKill),reinterpret_cast<void**>(&originalKill));
    if(status!=MH_OK){
        // A failed creation owns no hook. Do not remove another owner's hook.
        originalKill=nullptr;
        SKSE::log::warn("Marksmanship direct kill attribution hook creation: {}",static_cast<int>(status));
        return;
    }
    status=MH_EnableHook(entry);
    if(status!=MH_OK){
        MH_RemoveHook(entry); // Only the hook successfully created above.
        originalKill=nullptr;
    }
    SKSE::log::info("Marksmanship direct kill attribution hook: {}",static_cast<int>(status));
}
}
