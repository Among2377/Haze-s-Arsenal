#pragma once
#include "BodyEffects.h"
#include "ModRuntime.h"
#include "../../marksmanship/src/Runtime.h"

// Connect only existing, approved perks. No new body masks, chance, magnitude,
// duration, stagger animation or attack cancellation is authored here.
namespace hazePerkBodyEffects {
inline void provide(const hazeEffects::HitInfo& hit,hazeEffects::Requests<>& requests){
 // No part mask: Witch Hunter has always applied to every confirmed or unknown
 // body region. Its ShellHits claim and serialized ten-second gate already ran.
 hazeEffects::witchHunterRequest(hit.castIntent,hit.cls,hit.weapon?hit.weapon->GetFormID():0,requests);
}
inline bool current(const hazeCastInterrupt::PerkIntent& intent){
 std::scoped_lock guard(hazeSkill::mutex);
 auto player=RE::PlayerCharacter::GetSingleton();auto form=player?player->GetEquippedObject(false):nullptr;
 auto weapon=form?form->As<RE::TESObjectWEAP>():nullptr;
 const auto active=std::atomic_load(&hazeModRuntime::published);
 const auto owner=active&&weapon&&active->weapon==weapon->GetFormID()?active->id:0u;
 return hazeCastInterrupt::sameOwner(intent,hazeSkill::enabled(),hazeSkill::rank(intent.perk),
  hazeSkill::sessionGeneration,hazeSkill::epoch,weapon?weapon->GetFormID():0,owner);
}
inline void requested(const hazeCastInterrupt::PerkIntent& intent){
 std::scoped_lock guard(hazeSkill::mutex);
 if(hazeSkill::enabled()&&hazeSkill::sessionGeneration==intent.session&&hazeSkill::epoch==intent.epoch)
  hazeSkill::notifyProc(intent.perk);
}
inline void init(){
 hazeEffects::castGuard.store(current,std::memory_order_release);
 hazeEffects::castRequested.store(requested,std::memory_order_release);
 hazeEffects::setProvider(provide);
}
}
