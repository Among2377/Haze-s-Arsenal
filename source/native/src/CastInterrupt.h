#pragma once
#include "CastInterruptPolicy.h"
#include <RE/Skyrim.h>

namespace hazeCastInterrupt {
static_assert(static_cast<unsigned>(RE::MagicCaster::State::kCharging)==charging);
static_assert(static_cast<unsigned>(RE::MagicCaster::State::kCasting)==casting);
inline Receipt capture(RE::Actor* target){
 Receipt receipt;if(!target)return receipt;
 unsigned index=0;
 for(auto source:{RE::MagicSystem::CastingSource::kLeftHand,RE::MagicSystem::CastingSource::kRightHand}){
  auto caster=target->GetMagicCaster(source);auto& hand=receipt.hands[index++];
  if(!caster)continue;
  hand.state=static_cast<unsigned>(caster->state.get());
  if(caster->currentSpell){
   hand.spell=caster->currentSpell->GetFormID();
   hand.ordinary=caster->currentSpell->GetSpellType()==RE::MagicSystem::SpellType::kSpell;
  }
 }
 return receipt;
}
// One official engine request, no refund or graph/AI writes. Reject mixed
// unsupported active casters rather than cancelling an unrelated staff/scroll.
// A true result records a request, not proof of animation/AI recovery.
inline bool request(RE::Actor* target,const Receipt& receipt){
 if(!target||target->IsDead()||!target->Is3DLoaded()||target->IsInKillMove()||!matches(receipt,capture(target)))return false;
 target->InterruptCast(false);return true;
}
}
