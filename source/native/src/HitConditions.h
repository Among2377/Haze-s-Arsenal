#pragma once
#include "HitConditionPolicy.h"
#include "CastInterruptPolicy.h"
#include "LocationalExpansion.h"
#include "../../marksmanship/src/SneakDamagePolicy.h"
#include <RE/Skyrim.h>
#include <atomic>

// Read-only condition values for a live, synchronous Haze hit invocation.
// The direct CIF damage path is independent of this optional condition snapshot.
// A CIF callback that has already returned supplies NO same-invocation proof:
// addresses, handles, flags and a recent timestamp may all be reused. No closed
// callback table is retained or adopted. CIF-before-Haze therefore has unknown
// location CONDITIONS, while its existing damage multiplier remains unchanged.
namespace hazeHit {
inline std::atomic_uint32_t session{1};
inline void newSession(){session.fetch_add(1,std::memory_order_acq_rel);}
struct Snapshot;
inline thread_local Snapshot* active=nullptr;
enum class Cif:std::uint8_t{none,joined,discarded,adopted};
struct Snapshot{
 const RE::HitData* key=nullptr;RE::FormID target=0;const RE::TESObjectWEAP* weapon=nullptr;
 std::uint32_t targetHandle=0,hitTarget=0,source=0,projectile=0,aggressor=0,flagBits=0,session=0;
 bool terminal=false;Cif cif=Cif::none;
 unsigned joins=0;
 bool blockedFlag=false,blockWithWeaponFlag=false,sneakAttack=false;
 Critical critical;
 float sneakMultiplier=std::numeric_limits<float>::quiet_NaN();
 Damage damage;
 bool locationKnown=false;hazeLocation::Region region=hazeLocation::Region::unknown;
 hazeLocation::DetailRegion detail=hazeLocation::DetailRegion::none;
 hazeLocation::expansion::Location extra=hazeLocation::expansion::Location::none;
 std::uint32_t slots=0;float locationFactor=std::numeric_limits<float>::quiet_NaN();
 haze::marksmanship::SneakDamageAdjustment sneakDamage; // terminal scope only
 std::uint64_t shot=0;std::uint32_t pellet=0;
 hazeCastInterrupt::PerkIntent castIntent; // same open hit only; no retained Actor/caster pointers
 bool healthRead=false;Health hp;
 Block block()const{return hazeHit::block(blockedFlag,blockWithWeaponFlag);}
 bool live()const{return active==this&&session==hazeHit::session.load(std::memory_order_acquire);}
 // Never use a copied snapshot, a nested parent's snapshot, or an old session.
 bool locationConfirmed()const{return live()&&locationKnown&&(cif==Cif::joined||cif==Cif::adopted);}
};
inline float resolvedSneakMultiplier(const RE::HitData& h){
 const float value=h.bonusHealthDamageMult;
 return h.flags.any(RE::HitData::Flag::kSneakAttack)&&std::isfinite(value)&&value>0.f?
  value:std::numeric_limits<float>::quiet_NaN();
}
inline Snapshot capture(const RE::HitData& h,RE::Actor* target,std::uint32_t projectile){
 Snapshot s;s.key=&h;s.target=target?target->GetFormID():0;s.weapon=h.weapon;
 s.targetHandle=target?target->GetHandle().native_handle():0;s.hitTarget=h.target.native_handle();
 s.source=h.sourceRef.native_handle();s.projectile=projectile;s.aggressor=h.aggressor.native_handle();
 s.flagBits=static_cast<std::uint32_t>(h.flags.underlying());s.session=session.load(std::memory_order_acquire);
 s.blockedFlag=h.flags.any(RE::HitData::Flag::kBlocked);
 s.blockWithWeaponFlag=h.flags.any(RE::HitData::Flag::kBlockWithWeapon);
 s.sneakAttack=h.flags.any(RE::HitData::Flag::kSneakAttack);
 s.sneakMultiplier=resolvedSneakMultiplier(h);
 s.critical.flag=h.flags.any(RE::HitData::Flag::kCritical);
 s.critical.ignore=h.flags.any(RE::HitData::Flag::kIgnoreCritical);
 return s;
}
// These values are necessary but are NOT a stand-alone call identifier. They
// are compared only inside a still-open terminal Haze invocation containing one
// synchronous CIF callback. The resolved projectile is explicit so sourceRef=0
// cannot accidentally conflate different thread-local fallback projectiles.
inline bool sameLiveIdentity(const Snapshot& a,const Snapshot& b){
 return a.key==b.key&&a.target&&a.target==b.target&&a.weapon&&a.weapon==b.weapon&&
  a.targetHandle&&a.targetHandle==b.targetHandle&&a.hitTarget==a.targetHandle&&b.hitTarget==b.targetHandle&&
  a.projectile&&a.projectile==b.projectile&&a.source==b.source&&
  a.aggressor&&a.aggressor==b.aggressor&&a.flagBits==b.flagBits&&a.session==b.session;
}
// CIF-before-Haze handoff. When CIF hooks the hit after Haze, CIF calls its synchronous location callback
// and then, on the same thread, the Haze hit hook (game log: "head source=cif-before-haze"). The callback
// offers its result here only when it did NOT join an open Haze hit; the Haze hook takes it at its very first line
// (every invocation, eligible or not, so a result never outlives the next Haze hook on this thread) and adopts it into
// its fresh terminal snapshot only for the same HitData address, hit target, projectile and session. A callback whose
// hit never reached Haze can therefore be adopted only by the next Haze hit on this thread with that same projectile,
// target and HitData address. Adoption copies location conditions only; the location damage was already applied once.
struct CifResult{
 const RE::HitData* key=nullptr;std::uint32_t target=0,projectile=0,session=0;
 bool known=false;hazeLocation::Region region=hazeLocation::Region::unknown;
 hazeLocation::DetailRegion detail=hazeLocation::DetailRegion::none;
 hazeLocation::expansion::Location extra=hazeLocation::expansion::Location::none;
 std::uint32_t slots=0;float factor=std::numeric_limits<float>::quiet_NaN();
};
inline thread_local CifResult offeredCif;
inline void offerCif(const RE::HitData& h,std::uint32_t projectile,const CifResult& location){
 offeredCif=location;offeredCif.key=&h;offeredCif.target=h.target.native_handle();offeredCif.projectile=projectile;
 offeredCif.session=session.load(std::memory_order_acquire);
}
inline CifResult takeCif(){const auto r=offeredCif;offeredCif={};return r;}
inline bool adopt(Snapshot& s,const CifResult& r){
 if(!r.key||!s.live()||!s.terminal||s.cif!=Cif::none||s.joins)return false;
 if(r.key!=s.key||!r.target||r.target!=s.hitTarget||!r.projectile||r.projectile!=s.projectile||r.session!=s.session)return false;
 s.locationKnown=r.known;s.region=r.region;s.detail=r.detail;s.extra=r.extra;s.slots=r.slots;
 if(r.known)s.locationFactor=r.factor;
 s.cif=Cif::adopted;return true;
}
// Compatibility no-op for the old reset call; no cross-callback records exist.
inline void clearClosed(){}
// terminal=true is Haze's eligible firearm hit hook; false is its CIF callback.
class Scope{
 Snapshot own;Snapshot* parent=nullptr;Snapshot* joined=nullptr;
public:
 Scope(RE::HitData& h,RE::Actor* target,bool terminal,std::uint32_t projectile){
  own=capture(h,target,projectile);own.terminal=terminal;
  // Same-role recursion is another invocation. A second nested CIF callback is
  // also isolated: locational HitScope normally rejects it before arriving here.
  // CIF-first is never treated as an enclosing hit engine invocation.
  if(active&&active->live()&&active->terminal&&!terminal&&active->joins==0&&sameLiveIdentity(*active,own)){
   joined=active;++joined->joins;joined->cif=Cif::joined;return;
  }
  parent=active;
  if(parent&&parent->key==&h)own.cif=Cif::discarded;
  active=&own;
 }
 ~Scope(){if(joined){--joined->joins;return;}active=parent;}
 Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
};
inline Snapshot* current(const RE::HitData& h){return active&&active->key==&h&&active->live()?active:nullptr;}
inline void record(const RE::HitData& h,Stage stage){if(auto s=current(h))s->damage.record(stage,h.totalDamage);}
inline void recordCritical(const RE::HitData& h,bool custom){if(auto s=current(h)){s->critical.custom=custom;s->critical.customKnown=true;}}
inline bool applySneak(RE::HitData& h,haze::marksmanship::SneakPerkEffect effect,float pendingHead){
 auto s=current(h);
 if(!s||!s->terminal)return false;
 const bool sneak=s->sneakAttack&&h.flags.any(RE::HitData::Flag::kSneakAttack);
 const bool applied=s->sneakDamage.apply(sneak,effect,h.totalDamage,h.bonusHealthDamageMult,pendingHead);
 s->sneakMultiplier=resolvedSneakMultiplier(h);
 return applied;
}
inline bool resolveSneakLocation(RE::HitData& h,bool head){
 auto s=current(h);
 if(!s||!s->terminal||s->cif!=Cif::joined||s->joins!=1)return false;
 const bool sneak=s->sneakAttack&&h.flags.any(RE::HitData::Flag::kSneakAttack);
 const bool applied=s->sneakDamage.resolveLocation(sneak,head,h.totalDamage,h.bonusHealthDamageMult);
 s->sneakMultiplier=resolvedSneakMultiplier(h);
 return applied;
}
inline void recordShot(const RE::HitData& h,std::uint64_t shot,std::uint32_t pellet){if(auto s=current(h)){s->shot=shot;s->pellet=pellet;}}
inline bool recordCastIntent(const RE::HitData& h,const hazeCastInterrupt::PerkIntent& intent){
 if(auto s=current(h);s&&s->terminal&&h.weapon&&intent.valid()&&h.weapon->GetFormID()==intent.weapon){s->castIntent=intent;return true;}
 return false;
}
// Lazy: only a condition that needs health pays for the two actor-value reads.
inline Health health(Snapshot& s,RE::Actor* target){
 if(!s.live()||!target||s.targetHandle!=target->GetHandle().native_handle()||s.target!=target->GetFormID())return {};
 if(!s.healthRead){s.hp=hazeHit::health(target->GetActorValue(RE::ActorValue::kHealth),target->GetActorValueMax(RE::ActorValue::kHealth));s.healthRead=true;}
 return s.hp;
}
}
