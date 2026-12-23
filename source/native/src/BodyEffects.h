#pragma once
#include "BodyEffectPolicy.h"
#include "BodyEffectRuntimePolicy.h"
#include "CastInterrupt.h"
#include "StaggerBridge.h"
#include "LocationalDamage.h"
#include <atomic>
#include <chrono>
#include <mutex>
#include <random>

// path for PERK-driven body-hit add-on effects. G19 connects only the existing Witch Hunter's immutable intent.
// Other hits have no requests. Without a provider the hook still takes only a
// relaxed atomic load and a branch (no lookup/allocation/lock/task).
// Flow for an eligible player firearm hit, after the engine applied it and while
// the same hit's condition snapshot is still open:
//   provider(HitInfo) -> Requests -> admit (filters, cooldown, once per
//   shot x target x kind, one chance roll) -> main-thread task with handle +
//   session + value copy -> re-validation -> executor.
// Damage, XP, approved multipliers and existing perk effects are untouched.
namespace hazeEffects {
// What a perk provider sees for one hit. Valid only during the call: never
// store `target`/`weapon` or the struct itself.
struct HitInfo{
 RE::Actor* target=nullptr;const RE::TESObjectWEAP* weapon=nullptr;
 unsigned cls=6;Conditions conditions;                       // cls 0..5; conditions.wear filled lazily by the runtime
 hazeLocation::Region region=hazeLocation::Region::unknown;
 hazeLocation::DetailRegion detail=hazeLocation::DetailRegion::none;
 hazeLocation::expansion::Location extra=hazeLocation::expansion::Location::none;
 std::uint64_t shot=0;std::uint32_t pellet=0;
 bool staggering=false;                                      // target state when the hook runs
 hazeCastInterrupt::PerkIntent castIntent;                    // immutable pre-hit perk decision; default = no request
};
using Provider=void(*)(const HitInfo&,Requests<>&);
inline std::atomic<Provider> provider{nullptr};
using CastGuard=bool(*)(const hazeCastInterrupt::PerkIntent&);
using CastRequested=void(*)(const hazeCastInterrupt::PerkIntent&);
inline std::atomic<CastGuard> castGuard{nullptr};
inline std::atomic<CastRequested> castRequested{nullptr};
inline std::mutex tableMutex;                                 // only around admit(); never held across engine calls
inline hazeHit::ShotTargetOnce<256> once;
inline Cooldowns<256> cooldowns;
inline WorkGate work;
inline constexpr std::uint32_t queueLimit=64;
inline std::atomic_uint64_t admitted{0},executed{0},dropped{0};
inline double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
inline void setProvider(Provider p){std::scoped_lock guard(tableMutex);work.cancelPending();provider.store(p,std::memory_order_release);once.clear();cooldowns.clear();}
inline bool active(){return provider.load(std::memory_order_relaxed)!=nullptr&&work.token()!=0;}
inline void suspend(){work.suspend();std::scoped_lock guard(tableMutex);once.clear();cooldowns.clear();}
inline void reset(){suspend();} // pending Lease counts survive resets until their owning tasks are destroyed
inline void begin(){std::scoped_lock guard(tableMutex);once.clear();cooldowns.clear();work.resume();}

inline Part partOf(const hazeHit::Snapshot& s,bool& known){
 using L=hazeLocation::expansion::Location;using R=hazeLocation::Region;
 known=false;if(!s.locationConfirmed())return Part::torso;
 if(hazeLocation::expansion::equipment(s.extra)){known=true;return Part::equipment;}
 switch(s.extra){
  case L::tail:case L::wing_left:case L::wing_right:case L::mammoth_trunk:case L::claw_left:case L::claw_right:
  case L::mechanical_com:case L::mechanical_chassis_lid:
  case L::netch_tentacle_front_left:case L::netch_tentacle_front_right:case L::netch_tentacle_mid_left:
  case L::netch_tentacle_mid_right:case L::netch_tentacle_back_left:case L::netch_tentacle_back_right:
   known=true;return Part::creature;
  default:break;
 }
 switch(s.region){
  case R::head:known=true;return Part::head;
  case R::neck:known=true;return Part::neck;
  case R::torso:known=true;return Part::torso;
  case R::arms:known=true;return Part::arms;
  case R::legs:known=true;return Part::legs;
  default:return Part::torso;                                 // unknown region: known stays false
 }
}
inline bool keyword(RE::Actor* a,const char* k){return a&&a->HasKeywordString(k);}
inline std::uint16_t immuneBits(RE::Actor* t,std::uint16_t wanted){
 std::uint16_t out=0;if(!t||!wanted)return out;
 auto race=t->GetRace();
 if((wanted&dead)&&t->IsDead())out|=dead;
 if((wanted&dragon)&&keyword(t,"ActorTypeDragon"))out|=dragon;
 if((wanted&large)&&((race&&race->data.flags.any(RE::RACE_DATA::Flag::kNoKnockdowns,RE::RACE_DATA::Flag::kImmobile,RE::RACE_DATA::Flag::kNotPushable))||keyword(t,"ActorTypeGiant")||keyword(t,"ActorTypeDragon")))out|=large;
 if((wanted&essential)&&(t->IsEssential()||t->IsProtected()))out|=essential;
 if((wanted&undead)&&keyword(t,"ActorTypeUndead"))out|=undead;
 if((wanted&dwarven)&&keyword(t,"ActorTypeDwarven"))out|=dwarven;
 if((wanted&staggered)&&t->IsStaggering())out|=staggered;
 if((wanted&player)&&t==RE::PlayerCharacter::GetSingleton())out|=player;
 if((wanted&ragdoll)&&t->IsInRagdollState())out|=ragdoll;
 return out;
}
inline bool castingSpell(RE::Actor* a){
 return hazeCastInterrupt::capture(a).valid();
}
// Provider data contract: dedicated scriptless single-AV-effect, target-actor,
// fire-and-forget spell. Spec.duration must match the immutable ESP duration;
// engine perks/resistance own the actual lifetime. No MGEF/SPEL/ActiveEffect
// magnitude or timer writes. Timed add is explicitly unsupported BEFORE admit.
// Archetype checks do not prove absence of attached Papyrus VMAD: a future
// Provider's dedicated ESP records need separate script/VMAD authoring validation.
inline RE::SpellItem* timedSpell(const Spec& s){
 if(!s.valid()||!timed(s.kind)||!runtimeModeSupported(s))return nullptr;
 auto spell=RE::TESForm::LookupByID<RE::SpellItem>(s.spell);
 if(!spell||spell->GetSpellType()!=RE::MagicSystem::SpellType::kSpell||
    spell->GetCastingType()!=RE::MagicSystem::CastingType::kFireAndForget||
    spell->GetDelivery()!=RE::MagicSystem::Delivery::kTargetActor||spell->effects.size()!=1)return nullptr;
 const auto effect=spell->effects[0];if(!effect||!effect->baseEffect)return nullptr;
 const auto base=effect->baseEffect;
 using A=RE::EffectArchetypes::ArchetypeID;using F=RE::EffectSetting::EffectSettingData::Flag;
 if((base->data.archetype!=A::kValueModifier&&base->data.archetype!=A::kPeakValueModifier)||
    base->data.flags.any(F::kNoDuration,F::kNoMagnitude,F::kNoRecast)||effect->conditions.head||base->conditions.head||
    effect->effectItem.area||!effect->effectItem.duration||float(effect->effectItem.duration)!=s.duration)return nullptr;
 return spell;
}
struct LiveSpell {RE::ActiveEffect* effect=nullptr;bool ambiguous=false;};
inline LiveSpell liveSpell(RE::Actor* target,RE::SpellItem* spell,const RE::ActorHandle& caster){
 LiveSpell out;std::size_t visited=0;
 if(auto list=target->GetActiveEffectList())for(auto effect:*list){
  if(++visited>128)return {nullptr,true}; // no ownership decision from a partial list
  if(!effect||effect->spell!=spell||effect->caster!=caster||effect->flags.any(RE::ActiveEffect::Flag::kInactive,RE::ActiveEffect::Flag::kDispelled))continue;
  if(out.effect)return {nullptr,true};out.effect=effect;
 }
 return out;
}
// Main-task-only, bounded ownership records. No stored/dereferenced ActiveEffect
// pointers: engine ID plus observed elapsed/magnitude and caster identify the
// single effect we just created. Unknown/restored/externally replaced effects
// are not dispelled or refreshed. No reconstruction of additive stack counts.
struct OwnedSpell {
 RE::ActorHandle target,caster;RE::FormID spell=0;Kind kind=Kind::none;
 std::uint16_t effectId=0;WorkGate::Token epoch=0;std::uint32_t session=0;
 float requested=0,observedMagnitude=0,lastElapsed=0;bool used=false;
};
inline std::array<OwnedSpell,256> ownedSpells{};
inline OwnedSpell* reclaimOwnedSpell(WorkGate::Token epoch,std::uint32_t session){
 // Only on saturation: bounded, on-demand inspection, never world polling.
 for(auto& row:ownedSpells){
  if(!row.used)return &row;
  if(row.epoch!=epoch||row.session!=session){row.used=false;return &row;}
  const auto actor=row.target.get();auto spell=RE::TESForm::LookupByID<RE::SpellItem>(row.spell);
  if(!actor||actor->IsDead()||!spell){row.used=false;return &row;}
  const auto live=liveSpell(actor.get(),spell,row.caster);
  if(!live.ambiguous&&(!live.effect||live.effect->usUniqueID!=row.effectId)){row.used=false;return &row;}
 }return nullptr; // ambiguous/partial scans are not proof that the owned effect ended
}
inline bool applySpell(RE::Actor* target,const Spec& s,WorkGate::Token epoch,std::uint32_t session){
 auto spell=timedSpell(s);auto pc=RE::PlayerCharacter::GetSingleton();
 if(!spell||!pc||!work.valid(epoch)||session!=hazeHit::session.load(std::memory_order_acquire))return false;
 auto caster=pc->GetHandle(),handle=target->GetHandle();auto instant=pc->GetMagicCaster(RE::MagicSystem::CastingSource::kInstant);if(!instant)return false;
 const auto live=liveSpell(target,spell,caster);if(live.ambiguous)return false;
 OwnedSpell* owner=nullptr;OwnedSpell* free=nullptr;
 for(auto& row:ownedSpells){
  if(row.used&&(row.epoch!=epoch||row.session!=session||!row.target.get()))row.used=false;
  if(row.used&&row.target==handle&&row.spell==s.spell){if(owner)return false;owner=&row;}
  if(!row.used&&!free)free=&row;
 }
 float next=s.magnitude;
 if(live.effect){
  const auto effect=live.effect;
  if(!owner||owner->kind!=s.kind||owner->caster!=caster||owner->effectId!=effect->usUniqueID||
     !std::isfinite(effect->elapsedSeconds)||effect->elapsedSeconds<owner->lastElapsed||
     !std::isfinite(effect->magnitude)||effect->magnitude!=owner->observedMagnitude)return false;
  next=replacementMagnitude(s.stack,owner->requested,s.magnitude);if(!std::isfinite(next)||next<=0)return false;
  // Exact owned instance only. Never broad-dispel the same spell from a player.
  if(!target->DispelEffect(spell,caster,effect))return false;
  owner->used=false;
  const auto remaining=liveSpell(target,spell,caster);if(remaining.ambiguous||remaining.effect)return false;
 }else if(owner)owner->used=false;
 auto slot=owner?owner:free;if(!slot)slot=reclaimOwnedSpell(epoch,session);
 if(!slot||!work.valid(epoch)||session!=hazeHit::session.load(std::memory_order_acquire))return false;
 instant->CastSpellImmediate(spell,true,target,1,false,next,pc);
 const auto applied=liveSpell(target,spell,caster);
 if(applied.ambiguous||!applied.effect||!std::isfinite(applied.effect->magnitude)||!std::isfinite(applied.effect->elapsedSeconds)||
    !work.valid(epoch)||session!=hazeHit::session.load(std::memory_order_acquire))return false;
 *slot={handle,caster,s.spell,s.kind,applied.effect->usUniqueID,epoch,session,next,applied.effect->magnitude,applied.effect->elapsedSeconds,true};
 return true; // observed active instance; not a guarantee about downstream AI or AV recovery
}
// Ragdoll knockdown, independent of any poise mod.
// Same protections as the shotgun Boomstick perk; the caller's spec decides
// immunity/cooldown (anti stun-lock: staggered/ragdoll/large are Immune bits).
inline void knockdown(RE::Actor* target,float magnitude){
 auto pc=RE::PlayerCharacter::GetSingleton();auto race=target->GetRace();auto process=target->GetActorRuntimeData().currentProcess;
 if(!pc||!race||!process||target->IsInKillMove()||target->IsInRagdollState()||target->IsSwimming()||keyword(target,"ActorTypeDragon")||
    race->data.flags.any(RE::RACE_DATA::Flag::kNoKnockdowns,RE::RACE_DATA::Flag::kImmobile,RE::RACE_DATA::Flag::kNotPushable))return;
 process->KnockExplosion(target,pc->GetPosition(),std::clamp(std::isfinite(magnitude)&&magnitude>0?magnitude:1.f,.1f,4.f));
}
inline void execute(RE::ActorHandle handle,std::uint32_t session,WorkGate::Token epoch,Spec s){
 if(!work.valid(epoch)||!provider.load(std::memory_order_acquire)||!s.valid()||!runtimeModeSupported(s))return;
 auto target=handle.get();
 if(!target||target->IsDead()||!target->Is3DLoaded()||session!=hazeHit::session.load(std::memory_order_relaxed))return;
 if(s.immune&immuneBits(target.get(),s.immune))return; // live immunity, not a new roll or a new location snapshot
 switch(s.kind){
  case Kind::slow:case Kind::weaken:case Kind::bleed:if(!applySpell(target.get(),s,epoch,session))return;break;
  case Kind::castInterrupt:{
   const auto guard=castGuard.load(std::memory_order_acquire);
   if(!s.castIntent.valid()||!guard||!guard(s.castIntent)||!hazeCastInterrupt::request(target.get(),s.castIntent.cast))return;
   if(auto notify=castRequested.load(std::memory_order_acquire))notify(s.castIntent);
   break; // one official request, no magicka refund or persistent-effect removal
  }
  case Kind::stamina:case Kind::magicka:
   if(s.magnitude>0)target->AsActorValueOwner()->DamageActorValue(s.kind==Kind::stamina?RE::ActorValue::kStamina:RE::ActorValue::kMagicka,s.magnitude);
   break;
  case Kind::knockdown:knockdown(target.get(),s.magnitude);break;
  default:return;
 }
 executed.fetch_add(1,std::memory_order_relaxed);
}
// Called by Ballistics::hit after originalHit, inside the hit's open Scope.
inline void afterHit(RE::Actor* target,const RE::HitData& hit,unsigned cls){
 auto fn=provider.load(std::memory_order_acquire);if(!fn||!target||target->IsDead())return;
 const auto epoch=work.token();if(!work.valid(epoch))return;
 auto s=hazeHit::current(hit);if(!s||!s->shot)return;
 const auto session=s->session;const auto snapshot=*s; // immutable captured session, never retagged
 HitInfo info;info.target=target;info.weapon=hit.weapon;info.cls=cls;info.shot=s->shot;info.pellet=s->pellet;
 info.region=s->region;info.detail=s->detail;info.extra=s->extra;info.staggering=target->IsStaggering();
 info.castIntent=s->castIntent;
 auto& c=info.conditions;c.part=partOf(*s,c.partKnown);c.cls=cls;
 c.critical=s->critical.resolved()?Tri::yes:s->critical.customKnown?Tri::no:Tri::unknown;
 c.sneak=s->sneakAttack?Tri::yes:Tri::no;c.block=s->block();c.blockKnown=true;
 Requests<> requests;fn(info,requests);if(!requests.boundedSize()||!work.valid(epoch)||provider.load(std::memory_order_acquire)!=fn||
    session!=hazeHit::session.load(std::memory_order_acquire))return;
 const double t=now();const auto id=target->GetFormID();
 for(std::size_t i=0;i<requests.boundedSize();++i){
  const auto& r=requests.items[i];
  if(!r.enabled||!r.valid()||!runtimeModeSupported(r)||(timed(r.kind)&&!timedSpell(r)))continue;
  if(r.kind==Kind::castInterrupt){const auto guard=castGuard.load(std::memory_order_acquire);if(!r.castIntent.valid()||!guard||!guard(r.castIntent))continue;}
  Conditions rc=c;
  if((r.need&(partUnarmored|partLightOrNone))&&c.partKnown&&snapshot.slots)rc.wear=hazeLocation::wornState(target,snapshot.slots).armor;
  rc.immune=immuneBits(target,r.immune);
  Reason why;{std::scoped_lock guard(tableMutex);if(!work.valid(epoch)||provider.load(std::memory_order_acquire)!=fn||session!=hazeHit::session.load(std::memory_order_acquire))return;
   why=admit(r,rc,snapshot.shot,id,t,once,cooldowns,[&]{
    if(r.chance>=1.f||r.chance<=0.f)return 0.f; // an already-approved perk adds no random roll
    thread_local std::mt19937 rng(std::random_device{}());return std::generate_canonical<float,24>(rng);
   });}
  if(why!=Reason::fire)continue;
  admitted.fetch_add(1,std::memory_order_relaxed);
  auto lease=work.hold(epoch,queueLimit);auto tasks=SKSE::GetTaskInterface();
  if(!lease||!tasks){dropped.fetch_add(1,std::memory_order_relaxed);continue;}
  try{tasks->AddTask([lease,handle=target->GetHandle(),session,epoch,r]{execute(handle,session,epoch,r);});}
  catch(...){dropped.fetch_add(1,std::memory_order_relaxed);} // a rejected allocation releases the Lease without unwinding the hit
 }
}
}
