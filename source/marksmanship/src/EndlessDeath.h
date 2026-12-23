#pragma once
#include "../../native/src/DiagLog.h"   // HAZE_DIAG_INFO
#include "EndlessPolicy.h"
namespace hazeSkill {
// One event per completed player-attributed death. No per-hit weapon history,
// actor scan, Papyrus event or polling. A DOT kill qualifies while an AR is held.
class EndlessDeaths final : public RE::BSTEventSink<RE::TESDeathEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* e,RE::BSTEventSource<RE::TESDeathEvent>*) override {
        const auto next=RE::BSEventNotifyControl::kContinue;
        auto player=RE::PlayerCharacter::GetSingleton();
        if(!e||!e->dead||!player||e->actorKiller.get()!=player||!e->actorDying)return next;
        std::scoped_lock guard(mutex);
        auto victim=e->actorDying->As<RE::Actor>();
        auto item=player->GetEquippedObject(false);auto gun=item?item->As<RE::TESObjectWEAP>():nullptr;
        if(!endlessEligible(true,true,victim!=nullptr,type(gun),rank(51))||!refillLoaded||activeWeapon!=gun->GetFormID())return next;
        // Repeated delivery for the same corpse must not repeat the chance roll.
        if(!endlessRolls.insert(victim->GetFormID()).second)return next;
        const auto weapon=gun->GetFormID(),generation=sessionGeneration,owner=activeOwner;
        const auto handle=victim->GetHandle();
        const float chance=value(51,hazePerkValues::p51_chance),roll=randomUnit();
        const int rounds=std::max(0,static_cast<int>(value(51,hazePerkValues::p51_rounds)));   // no negative refund
        HAZE_DIAG_INFO("Endless death target={:08X} equippedAR={:08X} rank={} roll={:.4f} chance={:.2f} proc={}",victim->GetFormID(),weapon,rank(51),roll,chance,roll<chance);
        if(roll<chance)SKSE::GetTaskInterface()->AddTask([weapon,generation,handle,rounds,owner]{
            std::scoped_lock guard(mutex);auto actor=handle.get();auto p=RE::PlayerCharacter::GetSingleton();
            auto equipped=p?p->GetEquippedObject(false):nullptr;
            if(generation==sessionGeneration&&rank(51)&&actor&&actor->IsDead()&&equipped&&equipped->GetFormID()==weapon&&
                sameGunOwner(weapon,owner,activeWeapon,activeOwner)&&refillLoaded)
                refillLoaded(weapon,rounds,owner);
        });
        return next;
    }
};
inline EndlessDeaths endlessDeaths;
inline void installEndlessDeaths(){
    static bool installed=false;
    if(!level||installed)return;
    if(auto source=RE::ScriptEventSourceHolder::GetSingleton()){
        source->AddEventSink<RE::TESDeathEvent>(&endlessDeaths);installed=true;
        SKSE::log::info("Endless completed-death listener installed: player's kill + equipped AR");
    }
}
}
