#include "CrosshairBridge.h"
#include "HitOrder.h"
#include <utility>
#include <chrono>   // speed checks
#pragma once
#include "HookGuard.h"   // S2
#include "AimPredict.h"
#include "AdsProfile.h"
#include "AdsPolicy.h"
#include "../../shared/AdsState.h"
#include "AimBridge.h"
#include "MuzzleAnchor.h"
#include "BallisticPolicy.h"
#include "AmmoRacePolicy.h"
#include "ShotAccounting.h"
#include "ShotgunCatalog.h"
#include "DistanceFalloffCatalog.h"
#include "ShotgunLaunchPolicy.h"
#include "ShotgunAudioPolicy.h"
#include "CombatNotices.h"
#include "SpentBullet.h"
#include "ThreadProbe.h"
#include "MinHook.h"
#include <random>
#include <sstream>
#include <cstring>
#include <memory>
#include "../../marksmanship/src/Runtime.h"
#include "LocationalDamage.h"
#include "BodyEffects.h"
#include "HitLifetime.h"
#include "ModRuntime.h"
#include "InstanceClassPolicy.h"
#include "NpcGunPolicy.h"   // archerySpread
#include "DiagLog.h"   // phase 3
namespace ballistics {
inline std::unordered_map<RE::TESObjectWEAP*,ufg::GunTuning> tuning;
inline std::unordered_set<RE::TESObjectWEAP*> snipers;
inline std::unordered_map<RE::TESRace*,ufg::DamageRate> races;
struct AmmoIdentity {unsigned ammoClass;bool silver;};
inline std::unordered_map<RE::TESAmmo*,AmmoIdentity> ammoIdentities;
// damage multiplier of a modified/upgraded gun, captured per projectile at
// launch. Key = projectile handle (includes the reuse generation, unlike the FormID); every
// player launch writes or erases its key; entries older than 30 s are pruned.
inline std::mutex partDamageLock;
struct PartDamage{float multiplier=1.f;RE::FormID weapon=0;double time=0;
 bool falloffSet=false;std::optional<hazeShotgun::FalloffSpec> falloff;};   // R6: the fire-time falloff (set: replaces the form's)
inline std::unordered_map<std::uint32_t,PartDamage> partDamage;
inline std::unordered_map<RE::TESRace*,ufg::AmmoRaceRates> ammoRaceMatrix;
inline RE::TESRace* diagnosticUndeadRace=nullptr;
inline RE::TESAmmo* silver=nullptr;
inline std::unordered_set<RE::TESAmmo*> standardBullets;
inline float comparisonHealth=0;
inline RE::FormID comparisonWeapon=0;
inline RE::TESNPC *testHuman=nullptr,*testUndead=nullptr;
inline RE::BGSKeyword *silverKeyword=nullptr,*undeadKeyword=nullptr,*vampireKeyword=nullptr;
inline std::atomic_bool ready=false;
inline std::atomic_uint64_t launches=0,hits=0,unresolvedHits=0;
inline std::mutex sampleLock,receiptLock;
struct CalibrationSample {RE::ActorHandle actor;RE::FormID weapon=0;float before=0;bool eligible=false;RE::FormID ammo=0;const char* reason="No ordinary body hit recorded";};
inline CalibrationSample sample;
inline ufg::ShotReceipt receipt;
inline double receiptLaunchTime=0;
inline std::unordered_map<RE::TESObjectWEAP*,const hazeShotgun::ShotgunSpec*> shotguns;
// Built before ready is published, immutable during all active sessions.
inline std::unordered_map<RE::TESObjectWEAP*,const hazeShotgun::FalloffSpec*> distanceFalloffs;
inline bool pelletHooksOK=false;
inline std::array<RE::BGSProjectile*,2> audibleShellProjectiles{},fireOnlyShellProjectiles{};
// A bounded projectile registry, not a world actor scan. Weak handles are
// pruned only once invalid, because queued HitData may still own a projectile
// after impact/destruction. The group's XP claim survives any one sibling.
inline std::atomic_uint64_t nextShot=1; // gameplay shell identity; not debug
struct PelletGroup {
 std::shared_ptr<ufg::ShotXP> xp=std::make_shared<ufg::ShotXP>();
 std::uint64_t shot=nextShot.fetch_add(1,std::memory_order_relaxed);
 const hazeShotgun::ShotgunSpec* spec=nullptr;
 bool converted=false;   // R9: the class default warhead of an instance converted to the shotgun class
 hazeShotgun::FalloffSpec falloff{};   // R6: the pellets' fire-time falloff (the warhead's + the player's falloff parts)
 unsigned pelletCount=0; // Approved count for this shell, including perk bonus.
 RE::FormID weapon=0,ammo=0,shooter=0;
 RE::NiPoint3 origin{};
 std::atomic_bool vanillaEligible=false;
 std::atomic_uint64_t diagnosticId=0; // Shared shell identity; allocated only for debug hits.
#ifdef HAZE_SHOTGUN_TRACE
 unsigned traceShell=0;
 std::atomic_uint64_t traceUpdates=0,traceVelocity=0,traceCollisions=0,traceImpacts=0,traceHits=0;
#endif
};
struct PelletRecord {RE::ProjectileHandle handle;std::shared_ptr<PelletGroup> group;
 unsigned index=0; // Stable 0..63 within this exact shell; used only for debug/trace.
};
inline std::mutex pelletLock;
inline std::unordered_map<RE::FormID,PelletRecord> pellets;
inline double pelletPruneDue=0;
inline constexpr std::size_t pelletLimit=8192;
inline const hazeShotgun::ShotgunSpec* shotgunSpec(RE::TESObjectWEAP* gun){auto i=shotguns.find(gun);return i==shotguns.end()?nullptr:i->second;}
inline bool pelletRoom(unsigned count){
 const double now=std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
 std::vector<std::pair<RE::FormID,std::shared_ptr<ufg::ShotXP>>> retired;
 bool room;
 {std::scoped_lock guard(pelletLock);
  if(now>=pelletPruneDue){
   std::erase_if(pellets,[&](const auto& row){auto p=row.second.handle.get();
    // Processed/destroyed projectiles may still be owned by a queued HitData.
    // A weak handle becoming invalid proves there is no remaining hit source.
    const bool gone=!p;
    if(gone)retired.emplace_back(row.first,row.second.group->xp);return gone;
   });
   pelletPruneDue=now+5.;
  }
  room=count>0&&pellets.size()+count<=pelletLimit;
 }
 // No inversion between the projectile registry lock and the perk lock.
 for(const auto& [id,xp]:retired)hazeSkill::retiredShell(id,xp);
 return room;
}
// R9: the warhead the shot uses. A gun's own table (core / pack SHOTGUN, the form map) first; the player's held
// instance whose class is set to shotgun on a non-shotgun gun fires the class default (M1014 values, D13). NPCs and the
// akimbo never convert. Only the warhead changes - action, reload, input and pose stay the gun's own.
inline const hazeShotgun::ShotgunSpec* warheadSpec(RE::TESObjectWEAP* gun,bool player){
 const auto own=shotgunSpec(gun);if(own||!player||!gun||hazeAkimbo::weapon(gun->GetLocalFormID()))return own;
 const auto c=hazeModRuntime::activeFor(gun).cls;
 return hazeShotgun::warheadOf(own,c&&*c==hazeShotgun::shotgunClass,&hazeShotgun::classWarhead);
}
inline bool featureReadyFor(RE::TESObjectWEAP* gun,const hazeShotgun::ShotgunSpec* spec,unsigned count=0){
 if(!spec)return true;
 return count<=hazeShotgun::MaxPellets&&pelletHooksOK&&hazeShotgun::valid(*spec)&&tuning.contains(gun)&&gun->weaponData.rangedData&&gun->weaponData.rangedData->numProjectiles==1&&pelletRoom(count?count:spec->pellets.value);
}
inline bool featureReady(RE::TESObjectWEAP* gun,unsigned count=0){return featureReadyFor(gun,warheadSpec(gun,true),count);}   // the player's held gun
inline void beginShot(std::uint32_t token,RE::FormID weapon,RE::FormID ammo){
 auto gun=RE::TESForm::LookupByID<RE::TESObjectWEAP>(weapon);auto spec=warheadSpec(gun,true);   // R9
 // Called only for the player's authorized Weapon.Fire. Resolve perks once,
 // before the receipt lock, so a reset/change cannot split one shell's count.
 const unsigned count=spec?hazeShotgun::effectivePellets(spec->pellets,hazeSkill::extraShotgunPellets()):1;
 std::scoped_lock guard(receiptLock);receipt.begin(token,weapon,ammo,count);receiptLaunchTime=0;
}
inline std::shared_ptr<PelletGroup> pelletGroup(RE::Projectile* projectile,unsigned* index=nullptr){
 if(!projectile)return {};
 std::scoped_lock guard(pelletLock);auto found=pellets.find(projectile->GetFormID());if(found==pellets.end())return {};
 auto p=found->second.handle.get();
 if(!p||p.get()!=projectile)return {};
 if(index)*index=found->second.index;
 return found->second.group;
}
#ifdef HAZE_SHOTGUN_TRACE
// Test-build only. Bounded to six player shells and one record per phase per
// pellet. No new hooks, persistent actor pointers or world scans are added.
inline std::atomic_uint traceShells=0,traceRecoveryAttempts=0;
struct PelletTrace {std::shared_ptr<PelletGroup> group;unsigned index=0;};
inline PelletTrace pelletTrace(RE::Projectile* p){
 if(!p||!traceShells.load(std::memory_order_relaxed))return {};
 std::scoped_lock guard(pelletLock);auto found=pellets.find(p->GetFormID());
 if(found==pellets.end()||!found->second.group->traceShell)return {};
 auto live=found->second.handle.get();if(!live||live.get()!=p)return {};
 return {found->second.group,found->second.index};
}
inline bool tracePhase(std::atomic_uint64_t& mask,unsigned index){
 if(index>=hazeShotgun::MaxPellets)return false;
 const auto bit=std::uint64_t{1}<<index;
 return !(mask.fetch_or(bit,std::memory_order_relaxed)&bit);
}
inline void traceFlight(RE::Projectile* p,const PelletTrace& trace,const char* phase){
 if(!p||!trace.group)return;
 const auto& r=p->GetProjectileRuntimeData();
 HAZE_DIAG_INFO("ShotgunTrace {} shell={} pellet={} projectile={:08X} angleX={:.6f} angleZ={:.6f} velocity=({:.3f},{:.3f},{:.3f}) linear=({:.3f},{:.3f},{:.3f}) life={:.4f} destroyed={} processed={} destroyAfterHit={}",
  phase,trace.group->traceShell,trace.index,p->GetFormID(),p->GetAngleX(),p->GetAngleZ(),
  r.velocity.x,r.velocity.y,r.velocity.z,r.linearVelocity.x,r.linearVelocity.y,r.linearVelocity.z,r.livingTime,
  r.flags.any(RE::Projectile::Flags::kDestroyed),r.flags.any(RE::Projectile::Flags::kProcessedImpacts),r.flags.any(RE::Projectile::Flags::kDestroyAfterHit));
}
#endif
inline bool matchesPellet(const PelletGroup& group,RE::Projectile* p,RE::TESObjectWEAP* weapon,RE::Actor* shooter){
 if(!p||!weapon||!shooter||group.weapon!=weapon->GetFormID()||group.shooter!=shooter->GetFormID())return false;
 auto& runtime=p->GetProjectileRuntimeData();auto owner=runtime.shooter.get();
 return runtime.weaponSource==weapon&&owner.get()==shooter&&runtime.ammoSource&&runtime.ammoSource->GetFormID()==group.ammo;
}
inline double shotLaunchTime(){std::scoped_lock guard(receiptLock);return receiptLaunchTime;}
inline ufg::ShotReceipt shotReceipt(){std::scoped_lock guard(receiptLock);return receipt;}
inline float calibratedDamage(RE::TESForm* weapon){
 CalibrationSample saved;{std::scoped_lock guard(sampleLock);saved=sample;}
 auto console=RE::ConsoleLog::GetSingleton();
 auto actor=saved.actor.get();
 const char* error=!actor?"No live measurement target":!weapon||weapon->GetFormID()!=saved.weapon?"Gun differs from measurement":!saved.eligible?saved.reason:nullptr;
 if(error){if(console)console->Print("UFG calibration: %s; last ammo %08X",error,saved.ammo);SKSE::log::warn("Calibration rejected: {} ammo={:08X}",error,saved.ammo);return 0;}
 float current=actor->GetActorValue(RE::ActorValue::kHealth);
 float measured=ufg::settledDamage(saved.before,current,saved.eligible,!actor->IsDead());
 HAZE_DIAG_INFO("Calibration settled target={:08X} eligible={} before={:.3f} current={:.3f} damage={:.3f}",actor->GetFormID(),saved.eligible,saved.before,current,measured);
 if(measured<=0&&console)console->Print("UFG calibration: target died, HP did not settle, or no positive health loss. Use a fresh 10000 HP target and one ordinary body shot.");
 return measured;
}
inline bool hooksOK=false;
inline void (*recoilCallback)(RE::TESObjectWEAP*,float)=nullptr;
inline std::mutex bloomLock;
inline std::unordered_map<std::uint64_t,ufg::Bloom> bloom;
inline thread_local RE::Projectile* impactProjectile=nullptr;
inline std::atomic_uint64_t recoveryBlocked=0,spentCleaned=0;
inline bool spentBullet(RE::Projectile* p){
 return p&&p->GetProjectileRuntimeData().ammoSource&&combat::bullets.contains(p->GetProjectileRuntimeData().ammoSource);
}
// (corpse recovery report): the non-player actors a Haze bullet hit, per ammo (see ufg::blockMarkedRecovery).
struct HazeHitMark{RE::FormID ammo=0;double at=0;};
inline std::mutex hitMarkLock;
inline std::unordered_map<RE::FormID,std::vector<HazeHitMark>> hitMarks;
inline std::atomic_uint32_t markedAddReports=0;
inline double hitClock(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
// (F1, 1.5.97 report: the add guard never blocked a corpse round there): a second and third line that do not depend on the engine routing the corpse add through
// Actor::AddObjectToContainer (vtable 0x5A) or on the ArrowProjectile impact slot filling the hit marks.
//  - marks also come from the HitData-from-projectile hook (REL ID, installed on every runtime), before the engine's add;
//  - on an actor's first Haze hit per ammo its holding is recorded (ufg::LegitAmmo); container events keep it current, and a
//    sourceless Haze-ammo add to a marked actor is removed right after (the event line);
//  - looking at a dead marked actor (crosshair) or its death removes whatever is over the legit count (the corpse sweep).
namespace corpse {
inline std::mutex lock;
inline std::unordered_map<std::uint64_t,ufg::LegitAmmo> legit;   // actor << 32 | ammo
inline std::atomic_uint64_t eventRemoved=0,sweepRemoved=0,populateMarks=0;
inline thread_local bool ownAdd=false;   // our own give (NPC gun AI restock): the add guard lets it through
inline std::uint64_t key(RE::FormID a,RE::FormID m){return (static_cast<std::uint64_t>(a)<<32)|m;}
inline int held(RE::TESObjectREFR* r,RE::TESBoundObject* o){
 if(!r||!o)return 0;
 const auto counts=r->GetInventoryCounts([o](RE::TESBoundObject& b){return &b==o;},true);
 const auto it=counts.find(o);return it==counts.end()?0:std::max(0,it->second);
}
// the first Haze hit of this ammo on this actor: what it held before (the hit is processed before the engine's add)
inline void snapshot(RE::Actor* a,RE::TESAmmo* ammo){
 if(!a||!ammo)return;const auto k=key(a->GetFormID(),ammo->GetFormID());
 {std::scoped_lock g(lock);if(legit.contains(k))return;}
 const int n=held(a,ammo);
 std::scoped_lock g(lock);
 if(legit.size()>4096){std::scoped_lock m(hitMarkLock);std::erase_if(legit,[](const auto& e){return !hitMarks.contains(static_cast<RE::FormID>(e.first>>32));});}
 legit.try_emplace(k,ufg::LegitAmmo{n});
}
}
inline void markActor(RE::Actor* a,RE::TESAmmo* ammoForm){
 const auto player=RE::PlayerCharacter::GetSingleton();
 if(!a||a==player||!ammoForm)return;
 const auto ammo=ammoForm->GetFormID();const double now=hitClock();
 {
  std::scoped_lock guard(hitMarkLock);
  auto& marks=hitMarks[a->GetFormID()];bool found=false;
  for(auto& m:marks)if(m.ammo==ammo){m.at=now;found=true;}
  if(!found&&marks.size()<8)marks.push_back({ammo,now});
  if(hitMarks.size()>1024)std::erase_if(hitMarks,[now](const auto& e){for(const auto& m:e.second)if(now-m.at<=ufg::markKeepSeconds)return false;return true;});
 }
 corpse::snapshot(a,ammoForm);
}
inline void markHits(RE::Projectile* p){
 if(!spentBullet(p))return;
 auto* ammo=p->GetProjectileRuntimeData().ammoSource;
 for(auto* d:p->GetProjectileRuntimeData().impacts){
  if(!d)continue;const auto ref=d->collidee.get();markActor(ref?ref->As<RE::Actor>():nullptr,ammo);
 }
}
inline double markAge(RE::FormID actor,RE::FormID ammo){
 std::scoped_lock guard(hitMarkLock);
 const auto it=hitMarks.find(actor);if(it==hitMarks.end())return -1;
 for(const auto& m:it->second)if(m.ammo==ammo)return std::max(0.0,hitClock()-m.at);
 return -1;
}
using AddAmmoFn=void(*)(RE::Actor*,RE::TESBoundObject*,RE::ExtraDataList*,std::int32_t,RE::TESObjectREFR*);
inline AddAmmoFn originalAddAmmo=nullptr;
// (1.0, S2): addAmmo - no exception leaves the hook (HookGuard.h); calls the game function on through forwardAddAmmo
inline thread_local hazeHook::Done* addAmmoGuard=nullptr;
inline void forwardAddAmmo(RE::Actor* actor,RE::TESBoundObject* item,RE::ExtraDataList* extra,std::int32_t count,RE::TESObjectREFR* from){hazeHook::mark(addAmmoGuard);originalAddAmmo(actor,item,extra,count,from);}
inline void addAmmoBody(RE::Actor* actor,RE::TESBoundObject* item,RE::ExtraDataList* extra,std::int32_t count,RE::TESObjectREFR* from){
 if(corpse::ownAdd){forwardAddAmmo(actor,item,extra,count,from);return;}   // our own give (NPC gun AI restock)
 auto p=from?from->AsProjectile():nullptr;
#ifdef HAZE_SHOTGUN_TRACE
 const bool directSpent=spentBullet(p);
#endif
 if(!spentBullet(p))p=impactProjectile;
 bool block=ufg::blockRecoveredBullet(spentBullet(p),p&&p->GetProjectileRuntimeData().ammoSource==item,count,extra!=nullptr);
#ifdef HAZE_SHOTGUN_TRACE
 if(item&&combat::bullets.contains(item->As<RE::TESAmmo>())&&++traceRecoveryAttempts<=32)
  HAZE_DIAG_INFO("ShotgunTrace recovery actor={:08X} ammo={:08X} count={} extra={} from={:08X} fromType={} directSpent={} tlsProjectile={:08X} owned={} matching={} blocked={}",
   actor?actor->GetFormID():0,item->GetFormID(),count,extra!=nullptr,from?from->GetFormID():0,from?static_cast<unsigned>(from->GetFormType()):0,
   directSpent,impactProjectile?impactProjectile->GetFormID():0,spentBullet(p),p&&p->GetProjectileRuntimeData().ammoSource==item,block);
#endif
 // a Haze-bullet add to an actor that bullet hit (the corpse case, not tied to the projectile).
 if(auto* ammoItem=item?item->As<RE::TESAmmo>():nullptr;actor&&ammoItem&&combat::bullets.contains(ammoItem)&&actor!=RE::PlayerCharacter::GetSingleton()){
  const double age=markAge(actor->GetFormID(),ammoItem->GetFormID());const bool dead=actor->IsDead();
  // review M2: an add from a real reference (the player handing ammo over, a container, another actor) is never
  // a recovery; the engine's corpse / hit recovery adds come without a source (from=00000000 in the game log).
  const bool fromReference=from&&!from->AsProjectile();
  const bool marked=ufg::blockMarkedRecovery(true,false,age,dead,fromReference);
  if(hazeDiagOn() &&markedAddReports.fetch_add(1)<24)SKSE::log::info("Haze ammo add to actor={:08X} ammo={:08X} count={} extra={} from={:08X} dead={} markAge={:.1f} direct={} marked={} fromReference={}",
   actor->GetFormID(),ammoItem->GetFormID(),count,extra!=nullptr,from?from->GetFormID():0,dead,age,block,marked,fromReference);   // test builds
  block=block||marked;
 }
 if(block){
  auto n=++recoveryBlocked;if(n<=8)HAZE_DIAG_INFO("Spent bullet recovery blocked actor={:08X} ammo={:08X}",actor->GetFormID(),item->GetFormID());
  return;
 }
 forwardAddAmmo(actor,item,extra,count,from);
}
inline void addAmmo(RE::Actor* actor,RE::TESBoundObject* item,RE::ExtraDataList* extra,std::int32_t count,RE::TESObjectREFR* from){hazeHook::runVoid("addAmmo",addAmmoGuard,[&]{addAmmoBody(actor,item,extra,count,from);},[&]{originalAddAmmo(actor,item,extra,count,from);});}
namespace corpse {
// remove `n` rounds now (main thread); our own removal does not lower the legit count
inline void take(RE::Actor* a,RE::TESAmmo* ammo,int n,const char* line,std::atomic_uint64_t& counter){
 if(!a||!ammo||n<=0)return;
 {std::scoped_lock g(lock);if(auto it=legit.find(key(a->GetFormID(),ammo->GetFormID()));it!=legit.end())it->second.self+=n;}
 a->RemoveItem(ammo,n,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);
 ++recoveryBlocked;if(++counter<=8)HAZE_DIAG_INFO("Spent bullet recovery removed ({}) actor={:08X} ammo={:08X} rounds={}",line,a->GetFormID(),ammo->GetFormID(),n);
}
// our own give of Haze ammo to an actor (NPC gun AI restock): past the add guard, counted legit
inline void give(RE::Actor* a,RE::TESAmmo* ammo,int n){
 if(!a||!ammo||n<=0)return;
 {std::scoped_lock g(lock);if(auto it=legit.find(key(a->GetFormID(),ammo->GetFormID()));it!=legit.end())it->second.expect+=n;}
 ownAdd=true;a->AddObjectToContainer(ammo,nullptr,n,nullptr);ownAdd=false;
}
// the event line: every Haze-ammo move in or out of an actor that a Haze bullet hit
inline void containerChanged(const RE::TESContainerChangedEvent& e){
 if(e.itemCount<=0||!combat::active.load(std::memory_order_acquire))return;
 auto* ammo=RE::TESForm::LookupByID<RE::TESAmmo>(e.baseObj);
 if(!ammo||!combat::bullets.contains(ammo))return;
 if(e.oldContainer&&e.oldContainer!=0x14){std::scoped_lock g(lock);if(auto it=legit.find(key(e.oldContainer,e.baseObj));it!=legit.end())it->second.removed(e.itemCount);}
 if(!e.newContainer||e.newContainer==0x14)return;
 const auto ref=e.reference.get();
 const bool fromSource=e.oldContainer!=0||(ref&&!ref->AsProjectile());
 int recovered=0;
 {std::scoped_lock g(lock);auto it=legit.find(key(e.newContainer,e.baseObj));if(it==legit.end())return;recovered=it->second.added(e.itemCount,fromSource);}
 if(recovered<=0)return;
 const auto actorId=e.newContainer,ammoId=e.baseObj;
 SKSE::GetTaskInterface()->AddTask([actorId,ammoId,recovered]{
  auto* a=RE::TESForm::LookupByID<RE::Actor>(actorId);auto* m=RE::TESForm::LookupByID<RE::TESAmmo>(ammoId);
  if(!a||!m||!ufg::blockMarkedRecovery(true,false,markAge(actorId,ammoId),a->IsDead(),false))return;
  take(a,m,std::min(recovered,held(a,m)),"event",eventRemoved);
 });
}
// the corpse sweep: a dead marked actor keeps only its legit Haze ammo
inline void sweep(RE::Actor* a){
 if(!a||!a->IsDead()||a->IsPlayerRef())return;
 std::vector<std::pair<RE::FormID,ufg::LegitAmmo>> rows;
 {std::scoped_lock g(lock);const auto id=static_cast<std::uint64_t>(a->GetFormID());
  for(const auto& [k,v]:legit)if((k>>32)==id)rows.emplace_back(static_cast<RE::FormID>(k&0xFFFFFFFFu),v);}
 for(const auto& [ammoId,l]:rows){
  auto* m=RE::TESForm::LookupByID<RE::TESAmmo>(ammoId);if(!m)continue;
  if(!ufg::blockMarkedRecovery(true,false,markAge(a->GetFormID(),ammoId),true,false))continue;
  take(a,m,l.excess(held(a,m)),"corpse",sweepRemoved);
 }
}
// a load / new game: the recorded holdings belong to the old timeline (the next hit records again); marks stay as before
inline void clear(){std::scoped_lock g(lock);legit.clear();}
inline bool tracked(RE::FormID actor){std::scoped_lock g(hitMarkLock);return hitMarks.contains(actor);}
struct Sinks:RE::BSTEventSink<SKSE::CrosshairRefEvent>,RE::BSTEventSink<RE::TESDeathEvent>{
 RE::BSEventNotifyControl ProcessEvent(const SKSE::CrosshairRefEvent* e,RE::BSTEventSource<SKSE::CrosshairRefEvent>*)override{
  auto* a=e&&e->crosshairRef?e->crosshairRef->As<RE::Actor>():nullptr;
  if(a&&a->IsDead()&&tracked(a->GetFormID())){const auto id=a->GetFormID();SKSE::GetTaskInterface()->AddTask([id]{sweep(RE::TESForm::LookupByID<RE::Actor>(id));});}
  return RE::BSEventNotifyControl::kContinue;
 }
 RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* e,RE::BSTEventSource<RE::TESDeathEvent>*)override{
  auto* a=e&&e->dead&&e->actorDying?e->actorDying->As<RE::Actor>():nullptr;
  if(a&&tracked(a->GetFormID())){const auto id=a->GetFormID();SKSE::GetTaskInterface()->AddTask([id]{sweep(RE::TESForm::LookupByID<RE::Actor>(id));});}
  return RE::BSEventNotifyControl::kContinue;
 }
};
inline Sinks sinks;
inline void install(){
 if(auto s=SKSE::GetCrosshairRefEventSource())s->AddEventSink(&sinks);
 if(auto h=RE::ScriptEventSourceHolder::GetSingleton())h->AddEventSink<RE::TESDeathEvent>(&sinks);
 SKSE::log::info("Spent bullet corpse guard ready: hit marks from projectile HitData, container-event removal, corpse sweep");
}
}
inline REL::Relocation<bool(*)(RE::ArrowProjectile*,RE::hkpCollidable*)> originalCollision;
// (1.0, S2): collision - no exception leaves the hook (HookGuard.h); calls the game function on through forwardCollision
inline thread_local hazeHook::Forward<bool>* collisionGuard=nullptr;
inline bool forwardCollision(RE::ArrowProjectile* p,RE::hkpCollidable* hit){return hazeHook::mark<bool>(collisionGuard,originalCollision(p,hit));}
inline void collisionMove(RE::ArrowProjectile* p,const void* hits);   // below
inline bool collisionBody(RE::ArrowProjectile* p,RE::hkpCollidable* hit){
 struct Restore{RE::Projectile* prior;~Restore(){impactProjectile=prior;}} restore{impactProjectile};
 impactProjectile=p;
 collisionMove(p,hit);   // no-op when the front hook (below) already moved it
#ifdef HAZE_SHOTGUN_TRACE
 const auto trace=pelletTrace(p);
 if(trace.group&&tracePhase(trace.group->traceCollisions,trace.index))traceFlight(p,trace,"collision");
#endif
 return forwardCollision(p,hit);
}
inline bool collision(RE::ArrowProjectile* p,RE::hkpCollidable* hit){return hazeHook::run<bool>("collision",collisionGuard,[&]{return collisionBody(p,hit);},[&]{return originalCollision(p,hit);});}
// projectile speed = ammunition speed x the gun's scale (UFGGunTuning column 12 / pack
// STAT, every shooter) x the parts' projectile_speed (player only), 0.25..4 (ufg::projectileSpeedScale). Drop and range stay the
// ammunition's. Scaled once right after the launch; the first update of that projectile checks the engine kept the value (or
// scales a launch velocity that was still zero). Nothing is recorded at scale 1; the update hook reads one atomic otherwise.
// keyed by the projectile handle (+ its form, 5 s) - a reused FormID never takes another's scale.
struct SpeedCheck{float scale=1.f,base=0.f;std::chrono::steady_clock::time_point time{};RE::FormID form=0;};
inline std::mutex speedLock;inline std::unordered_map<std::uint32_t,SpeedCheck> speedChecks;inline std::atomic_uint speedPending=0;
inline float speedOf(const RE::NiPoint3& v){return std::sqrt(v.x*v.x+v.y*v.y+v.z*v.z);}
inline void scaleVelocity(RE::Projectile* p,float scale){auto& r=p->GetProjectileRuntimeData();r.velocity=r.velocity*scale;r.linearVelocity=r.linearVelocity*scale;}
inline void scaleProjectileSpeed(RE::Projectile* p,float scale){
 const float base=speedOf(p->GetProjectileRuntimeData().velocity);
 if(base>.001f)scaleVelocity(p,scale);
 const auto now=std::chrono::steady_clock::now();
 {std::scoped_lock guard(speedLock);
  if(speedChecks.size()>256)std::erase_if(speedChecks,[now](const auto& e){return now-e.second.time>std::chrono::seconds(5);});
  speedChecks[p->GetHandle().native_handle()]={scale,base,now,p->GetFormID()};speedPending.store(static_cast<unsigned>(speedChecks.size()),std::memory_order_relaxed);}
 static std::atomic_uint logs=0;
 if(hazeDiagOn() &&logs.fetch_add(1)<8)SKSE::log::info("Projectile speed x{:.2f}: {:08X} launch speed {:.0f} -> {:.0f}{}",scale,p->GetFormID(),base,base*scale,base>.001f?"":" (zero: scaled at its first update)");
}
inline void checkProjectileSpeed(RE::Projectile* p){
 SpeedCheck c;
 {std::scoped_lock guard(speedLock);const auto f=speedChecks.find(p->GetHandle().native_handle());if(f==speedChecks.end())return;
  if(f->second.form!=p->GetFormID()||std::chrono::steady_clock::now()-f->second.time>std::chrono::seconds(5)){speedChecks.erase(f);
   speedPending.store(static_cast<unsigned>(speedChecks.size()),std::memory_order_relaxed);return;}
  c=f->second;speedChecks.erase(f);speedPending.store(static_cast<unsigned>(speedChecks.size()),std::memory_order_relaxed);}
 const float now=speedOf(p->GetProjectileRuntimeData().velocity);const float want=c.base*c.scale;const char* what="kept";
 if(c.base<=.001f){if(now>.001f){scaleVelocity(p,c.scale);what="scaled at the first update";}}
 else if(std::fabs(now-c.base)<.03f*c.base&&std::fabs(now-want)>.03f*want){scaleVelocity(p,c.scale);what="reset by the engine - scaled again";}
 static std::atomic_uint logs=0;
 if(hazeDiagOn() &&logs.fetch_add(1)<8)SKSE::log::info("Projectile speed x{:.2f}: {:08X} first update speed {:.0f} ({})",c.scale,p->GetFormID(),now,what);
}
inline REL::Relocation<void(*)(RE::ArrowProjectile*,float)> originalProjectileUpdate;
// (1.0, S2): projectileUpdate - no exception leaves the hook (HookGuard.h); calls the game function on through forwardProjectileUpdate
inline thread_local hazeHook::Done* projectileUpdateGuard=nullptr;
inline void forwardProjectileUpdate(RE::ArrowProjectile* p,float dt){hazeHook::mark(projectileUpdateGuard);originalProjectileUpdate(p,dt);}
inline void projectileUpdateBody(RE::ArrowProjectile* p,float dt){
#ifdef HAZE_SHOTGUN_TRACE
 const auto trace=pelletTrace(p);
 const bool traceUpdate=trace.group&&tracePhase(trace.group->traceUpdates,trace.index);
 const RE::NiPointer<RE::Projectile> traceLifetime{traceUpdate?p:nullptr};
 if(traceUpdate)traceFlight(p,trace,"update-before");
 if(trace.group){
  const auto v=p->GetProjectileRuntimeData().velocity;
  const float speedSquared=v.x*v.x+v.y*v.y+v.z*v.z;
  if(std::isfinite(speedSquared)&&speedSquared>0.000001f&&tracePhase(trace.group->traceVelocity,trace.index))traceFlight(p,trace,"flight");
 }
#endif
 // Engine already updates this projectile. No world scan, timers, or persistent registry.
 if(spentBullet(p)){
  auto& runtime=p->GetProjectileRuntimeData();
  if(runtime.flags.any(RE::Projectile::Flags::kProcessedImpacts)||runtime.livingTime>=15.f){
   // Keep a shotgun snapshot while a queued actor hit still owns its source.
   // Invalid-handle pruning retires it without making a late valid hit lose XP.
   if(!pelletGroup(p))hazeSkill::retired(p);
   if(runtime.flags.none(RE::Projectile::Flags::kDestroyed)){++spentCleaned;p->Kill();}
#ifdef HAZE_SHOTGUN_TRACE
   if(traceUpdate)HAZE_DIAG_INFO("ShotgunTrace update-cleaned shell={} pellet={}",trace.group->traceShell,trace.index);
#endif
   return;
  }
 }
 if(speedPending.load(std::memory_order_relaxed))checkProjectileSpeed(p);
 forwardProjectileUpdate(p,dt);
#ifdef HAZE_SHOTGUN_TRACE
 if(traceUpdate)traceFlight(p,trace,"update-after");
#endif
}
inline void projectileUpdate(RE::ArrowProjectile* p,float dt){hazeHook::runVoid("projectileUpdate",projectileUpdateGuard,[&]{projectileUpdateBody(p,dt);},[&]{originalProjectileUpdate(p,dt);});}
inline REL::Relocation<bool(*)(RE::ArrowProjectile*)> originalImpact;
using LaunchFn=RE::ProjectileHandle*(*)(RE::ProjectileHandle*,RE::Projectile::LaunchData&);
inline LaunchFn originalLaunch=nullptr;
using PopulateProjectileFn=void(*)(RE::HitData*,RE::Actor*,RE::Actor*,RE::Projectile*);
inline PopulateProjectileFn originalPopulateProjectile=nullptr;
// (1.0, S2): populateProjectile - no exception leaves the hook (HookGuard.h); calls the game function on through forwardPopulateProjectile
inline thread_local hazeHook::Done* populateProjectileGuard=nullptr;
inline void forwardPopulateProjectile(RE::HitData* data,RE::Actor* aggressor,RE::Actor* target,RE::Projectile* projectile){hazeHook::mark(populateProjectileGuard);originalPopulateProjectile(data,aggressor,target,projectile);}
inline void populateProjectileBody(RE::HitData* data,RE::Actor* aggressor,RE::Actor* target,RE::Projectile* projectile){
 forwardPopulateProjectile(data,aggressor,target,projectile);
 // the hit mark from the hit itself (any shooter), independent of the ArrowProjectile impact slot
 if(target&&spentBullet(projectile)){
  markActor(target,projectile->GetProjectileRuntimeData().ammoSource);
  if(hazeDiagOn() &&corpse::populateMarks.fetch_add(1)<16)SKSE::log::info("Haze hit mark from HitData actor={:08X} ammo={:08X}",target->GetFormID(),projectile->GetProjectileRuntimeData().ammoSource->GetFormID());
 }
 if(!data||aggressor!=RE::PlayerCharacter::GetSingleton())return;
 auto group=pelletGroup(projectile);auto source=data->sourceRef.get();
 if(!group||!source||source.get()!=projectile||data->aggressor.get().get()!=aggressor||
    !matchesPellet(*group,projectile,data->weapon,aggressor))return;
 // Engine UseSkill runs BEFORE the existing health-application hook. Changing
 // only HitData.skill there would be too late for vanilla XP. This projectile
 // population hook has an explicit source, so queued impacts need no TLS guess.
 if(data->skill==RE::ActorValue::kArchery)group->vanillaEligible.store(true);
 data->skill=RE::ActorValue::kNone;
}
inline void populateProjectile(RE::HitData* data,RE::Actor* aggressor,RE::Actor* target,RE::Projectile* projectile){hazeHook::runVoid("populateProjectile",populateProjectileGuard,[&]{populateProjectileBody(data,aggressor,target,projectile);},[&]{originalPopulateProjectile(data,aggressor,target,projectile);});}
inline std::function<bool(RE::Actor*,RE::TESObjectWEAP*,RE::TESAmmo*)> npcLaunchGate;
inline float(*npcSpreadScale)(RE::Actor*)=nullptr;
inline std::optional<RE::NiPoint3>(*npcAimPoint)(RE::Actor*)=nullptr;   // the NPC gun AI's target point of this launch
inline void(*npcFlashCallback)(RE::Actor*,RE::BGSProjectile*,const RE::NiPoint3&,float,float)=nullptr;   // NPC muzzle flash   // N1: MCM [NpcGun] fSpread on NPC shots
inline std::function<bool(RE::TESObjectWEAP*,RE::TESAmmo*)> playerShotgunLaunchGate;
inline REL::Relocation<void(*)(RE::Actor*,RE::HitData&)> originalHit;
inline std::vector<std::string> split(const std::string& s){std::vector<std::string> result;std::istringstream in(s);std::string v;while(std::getline(in,v,'|'))result.push_back(v);return result;}
inline float number(const std::string& s,float lo,float hi){std::size_t end;float n=std::stof(s,&end);if(end!=s.size()||!std::isfinite(n)||n<lo||n>hi)throw std::runtime_error("invalid tuning");return n;}
inline void init(){
 hazeAim::init();
 auto d=RE::TESDataHandler::GetSingleton();
 shotguns.clear();snipers.clear();distanceFalloffs.clear();
 for(const auto& v:variants)if(auto spec=hazeDistance::specification(v.id))
  if(auto gun=d->LookupForm<RE::TESObjectWEAP>(v.id,v.owner))distanceFalloffs.emplace(gun,spec);
 // Keyword-registered extras inherit their selected gun profile, not equipped-gun state.
 // P3: a pack gun with FALLOFF uses its own (stable storage), else the base gun's like keyword extras.
 static std::array<hazeShotgun::FalloffSpec,hazeRegistry::extraCapacity> packFalloffs{};
 for(std::size_t k=0;k<hazeRegistry::extraCount;++k){
  if(const auto* g=hazePacks::gunOfSlot(hazeRegistry::originals+k);g&&g->falloff){
   packFalloffs[k]={hazeShotgun::feet(g->falloff->start),hazeShotgun::feet(g->falloff->end),{g->falloff->minimum}};
   distanceFalloffs.emplace(hazeRegistry::extraForms[k],&packFalloffs[k]);continue;
  }
  if(auto spec=hazeDistance::specification(variants[hazeRegistry::extraProfiles[k]].id))
   distanceFalloffs.emplace(hazeRegistry::extraForms[k],spec);
 }
 for(const auto& v:variants)if(v.cal==4)if(auto gun=d->LookupForm<RE::TESObjectWEAP>(v.id,v.owner))snipers.insert(gun);
 for(std::size_t k=0;k<hazeRegistry::extraCount;++k)if(hazePacks::classOf(hazeRegistry::originals+k,variants[hazeRegistry::extraProfiles[k]].cal)==4)snipers.insert(hazeRegistry::extraForms[k]);
 for(unsigned i=0;i<2;++i){
  audibleShellProjectiles[i]=d->LookupForm<RE::BGSProjectile>(0x283A+i,"Haze_Arsenal.esp");
  fireOnlyShellProjectiles[i]=d->LookupForm<RE::BGSProjectile>(0x3342+i,"Haze_Arsenal.esp");
  if(!fireOnlyShellProjectiles[i])SKSE::log::warn("Shotgun fire-only projectile missing local={:04X}; original projectile retained",0x3342+i);
 }
 // H1: every gun-table row with a shotgun specification (was a fixed list of seven FormIDs).
 for(const auto& v:variants)if(hazeShotgun::specification(v.id))if(auto gun=d->LookupForm<RE::TESObjectWEAP>(v.id,"Haze_Arsenal.esp"))
  shotguns.emplace(gun,hazeShotgun::specification(v.id));
 // R10: a REPLACE gun's SHOTGUN line wins over the core table (frozen pack storage: static lifetime).
 for(std::size_t s=0;s<hazeRegistry::originals&&s<variants.size();++s)if(const auto* g=hazePacks::replaceOfSlot(s);g&&g->shotgun)
  if(auto gun=d->LookupForm<RE::TESObjectWEAP>(variants[s].id,variants[s].owner))shotguns[gun]=&*g->shotgun;
 // Registered extras: a pack gun's SHOTGUN line, else their profile's constexpr shotgun spec (static lifetime: safe for in-flight shells).
 for(std::size_t k=0;k<hazeRegistry::extraCount;++k)if(auto spec=hazePacks::shotgunOf(hazeRegistry::originals+k,variants[hazeRegistry::extraProfiles[k]].id))shotguns.emplace(hazeRegistry::extraForms[k],spec);
 {unsigned n=0;for(const auto& g:hazePacks::defined)n+=g.shotgun.has_value();if(n)SKSE::log::info("Gun packs: {} SHOTGUN tables (R10) in the pellet map",n);}
 testHuman=d->LookupForm<RE::TESNPC>(0x820,"Haze_Arsenal.esp");testUndead=d->LookupForm<RE::TESNPC>(0x821,"Haze_Arsenal.esp");
 silver=d->LookupForm<RE::TESAmmo>(hazeAmmo::silver(0),"Haze_Arsenal.esp");silverKeyword=d->LookupForm<RE::BGSKeyword>(0x80a,"Haze_Arsenal.esp");
 undeadKeyword=d->LookupForm<RE::BGSKeyword>(0x13796,"Skyrim.esm");vampireKeyword=d->LookupForm<RE::BGSKeyword>(0xa82bb,"Skyrim.esm");
 for(auto file:{"UFGGunTuning.txt","UFGRaceDamage.txt"}){
  std::ifstream in(std::string("Data/SKSE/Plugins/")+file);std::string line;unsigned n=0;
  while(std::getline(in,line)){++n;if(!line.empty()&&line.back()=='\r')line.pop_back();if(line.empty()||line[0]=='#')continue;
   try{auto v=split(line);if(v.size()<2)throw std::runtime_error("columns");auto id=static_cast<RE::FormID>(std::stoul(v[1],nullptr,16));
    if(std::string_view(file)=="UFGGunTuning.txt"){
     if(v.size()!=9&&v.size()!=11&&v.size()!=12&&v.size()!=13)throw std::runtime_error("columns");   // horizontal recoil, its bias; projectile speed; equip move
     ufg::GunTuning g{number(v[2],0,10),number(v[3],0,10),number(v[4],0,10),number(v[5],0,15),number(v[6],0,30),number(v[7],0,2),number(v[8],0,4)};
     if(v.size()>=11){g.horizontal=number(v[9],0,10);g.bias=number(v[10],-1,1);}
     if(v.size()>=12)g.projectileSpeed=number(v[11],.25f,4);
     if(v.size()==13)g.equipMove=number(v[12],-50,50);
     if(g.maximum<g.spread)throw std::runtime_error("max cone");
     if(auto f=d->LookupForm<RE::TESObjectWEAP>(id,v[0]);f&&combat::firearms.contains(f))tuning[f]=g;
    }else{
     if(v.size()!=4)throw std::runtime_error("columns");ufg::DamageRate rate{number(v[2],0,5),number(v[3],0,5)};
     if(auto f=d->LookupForm<RE::TESRace>(id,v[0]))races[f]=rate;
    }
   }catch(const std::exception&){SKSE::log::error("Invalid {} row {} skipped",file,n);}
  }
 }
 // Registered extras inherit their profile's UFGGunTuning row (spread/recoil base).
 for(std::size_t k=0;k<hazeRegistry::extraCount;++k)if(auto o=hazeRegistry::originalForms[hazeRegistry::extraProfiles[k]])if(auto it=tuning.find(o);it!=tuning.end())tuning[hazeRegistry::extraForms[k]]=it->second;
 // a pack gun's STAT lines replace those fields of its inherited row.
 for(std::size_t k=0;k<hazeRegistry::extraCount;++k){
  const auto slot=hazeRegistry::originals+k;if(!hazePacks::isPack(slot))continue;
  auto it=tuning.find(hazeRegistry::extraForms[k]);if(it==tuning.end())continue;
  auto& g=it->second;float* field[7]{&g.recoil,&g.spread,&g.bloom,&g.maximum,&g.recovery,&g.crouch,&g.movement};unsigned n=0;
  for(std::size_t i=0;i<7;++i)if(auto v=hazePacks::stat(slot,i)){*field[i]=static_cast<float>(*v);++n;}
  if(auto v=hazePacks::stat(slot,10)){g.horizontal=static_cast<float>(*v);++n;}   // recoil_horizontal
  if(auto v=hazePacks::stat(slot,11)){g.bias=static_cast<float>(*v);++n;}         // recoil_horizontal_bias
  if(auto v=hazePacks::stat(slot,12)){g.projectileSpeed=static_cast<float>(*v);++n;}   // projectile_speed
  if(auto v=hazePacks::stat(slot,14)){g.equipMove=static_cast<float>(*v);++n;}   // equip_move_speed
  if(g.maximum<g.spread){SKSE::log::warn("Pack gun {:08X}: STAT max_spread {} below spread {} - raised to spread",hazeRegistry::extraForms[k]->GetFormID(),g.maximum,g.spread);g.maximum=g.spread;}
  if(n)SKSE::log::info("Pack gun {:08X}: {} tuning field(s) from STAT",hazeRegistry::extraForms[k]->GetFormID(),n);
 }
 // the equipped gun's base movement change, by weapon form (a class-changing part keeps it).
 hazeModRuntime::equipMove.clear();for(const auto& [w,t]:tuning)if(w&&t.equipMove!=0.f)hazeModRuntime::equipMove[w->GetFormID()]=t.equipMove;
 SKSE::log::info("Equip movement: {} guns with a base change",hazeModRuntime::equipMove.size());
 // Resolve forms once at data load. Hit handling performs only pointer/hash lookups.
 ammoIdentities.clear();ammoRaceMatrix.clear();ammoRaceMatrix.reserve(1024);
 for(unsigned c=0;c<hazeAmmo::count;++c){
  if(auto f=d->LookupForm<RE::TESAmmo>(hazeAmmo::standard(c),"Haze_Arsenal.esp"))ammoIdentities.emplace(f,AmmoIdentity{c,false});
  if(auto f=d->LookupForm<RE::TESAmmo>(hazeAmmo::silver(c),"Haze_Arsenal.esp"))ammoIdentities.emplace(f,AmmoIdentity{c,true});
 }
 diagnosticUndeadRace=d->LookupForm<RE::TESRace>(0xD53,"Skyrim.esm");
 std::ifstream matrixFile("Data/SKSE/Plugins/HazeAmmoRaceDamage.txt");std::string matrixLine;unsigned rowNumber=0,unavailable=0,invalid=0;
 if(!matrixFile)SKSE::log::error("HazeAmmoRaceDamage.txt missing; legacy damage rates retained");
 while(std::getline(matrixFile,matrixLine)){
  ++rowNumber;if(!matrixLine.empty()&&matrixLine.back()=='\r')matrixLine.pop_back();
  if(matrixLine.empty()||matrixLine[0]=='#')continue;
  auto row=ufg::parseAmmoRaceRow(matrixLine);
  if(!row){++invalid;SKSE::log::error("Invalid ammo race matrix row {} skipped",rowNumber);continue;}
  if(!d->LookupModByName(row->plugin)){++unavailable;continue;}
  auto race=d->LookupForm<RE::TESRace>(row->local,row->plugin);
  if(!race){++unavailable;continue;}
  if(!ammoRaceMatrix.emplace(race,row->rates).second){++invalid;SKSE::log::error("Duplicate ammo race row {} skipped",rowNumber);}
 }
 SKSE::log::info("Haze ammo-race matrix loaded={} unavailable={} invalid={} ammoIdentities={}",ammoRaceMatrix.size(),unavailable,invalid,ammoIdentities.size());
 standardBullets=combat::bullets;standardBullets.erase(silver);
 if(silver){
  bool before=silverKeyword&&silver->HasKeyword(silverKeyword);
  if(silverKeyword&&!before)silver->AddKeyword(silverKeyword);
  combat::bullets.insert(silver);
  SKSE::log::info("Silver material registry ammo={:08X} keywordBefore={} keywordAfter={} identityFallback=true",silver->GetFormID(),before,silverKeyword&&silver->HasKeyword(silverKeyword));
 }
 if(testUndead&&undeadKeyword&&!testUndead->HasKeyword(undeadKeyword))testUndead->AddKeyword(undeadKeyword);
 ready.store(hooksOK&&silver&&silverKeyword&&!tuning.empty()&&!races.empty(),std::memory_order_release);
 SKSE::log::info("Ballistics ready={} guns={} races={} silver={:08X}",ready.load(),tuning.size(),races.size(),silver?silver->GetFormID():0);
}
// ADS values of a weapon. A pack gun: its STAT, else its base gun's HazeADS entries (looked up
// by the base row's local id - the pack plugin's own local id may be no Haze gun, or another Haze gun's). Others: as before.
inline std::uint32_t adsKey(const RE::TESObjectWEAP* w){auto s=hazeRegistry::slotOf(w);return s&&hazePacks::isPack(*s)?variants[hazeRegistry::profileOfSlot(*s)].id:w->GetLocalFormID();}
inline float adsBaseScale(const RE::TESObjectWEAP* w,bool sniper){
 if(auto s=hazeRegistry::slotOf(w))if(auto v=hazePacks::stat(*s,8))return static_cast<float>(*v);
 const auto k=adsKey(w);return sniper&&!hazeADS::profiles.hasWeaponBaseSpread(k)?0.f:hazeADS::profiles.baseSpreadMultiplier(k);
}
inline float adsMaxScale(const RE::TESObjectWEAP* w,bool sniper){
 if(auto s=hazeRegistry::slotOf(w))if(auto v=hazePacks::stat(*s,9))return static_cast<float>(*v);
 const auto k=adsKey(w);return sniper&&!hazeADS::profiles.hasWeaponMaxSpread(k)?0.f:hazeADS::profiles.maxSpreadMultiplier(k);
}
// first-person ADS spread share (predicted aim point) - pack STAT ads_fp_spread_mult, else HazeADS (base gun's).
inline float adsFirstPersonScale(const RE::TESObjectWEAP* w){
 if(auto s=hazeRegistry::slotOf(w))if(auto v=hazePacks::stat(*s,13))return static_cast<float>(*v);
 return hazeADS::profiles.firstPersonSpread(adsKey(w));
}
inline float adsZoomOf(const RE::TESObjectWEAP* w,std::uint32_t profileId){
 if(auto s=w?hazeRegistry::slotOf(w):std::nullopt)if(auto v=hazePacks::adsZoom(*s))return static_cast<float>(*v);   // REPLACE too
 return hazeADS::profiles.get(profileId);
}
inline float recoilFor(RE::TESObjectWEAP* gun){auto i=tuning.find(gun);return i==tuning.end()?combat::kickDegrees:i->second.recoil;}
// horizontal recoil (degrees per shot) and its tendency (-1 left .. +1 right) of the gun's tuning row.
inline float recoilHorizontalFor(RE::TESObjectWEAP* gun){auto i=tuning.find(gun);return i==tuning.end()?0.f:i->second.horizontal;}
inline float recoilBiasFor(RE::TESObjectWEAP* gun){auto i=tuning.find(gun);return i==tuning.end()?0.f:i->second.bias;}
struct SpreadTuning {
 ufg::GunTuning gun;
 float baseScale=1.f,maxScale=1.f;
};
inline SpreadTuning spreadTuning(RE::TESObjectWEAP* weapon,const ufg::GunTuning& gun,
                                 const hazeMods::Modifiers& parts,const hazeSkill::SpreadPerks& perks,
                                 bool player,bool ads,bool npcAds=false){
 SpreadTuning result{gun};
 // an NPC gun AI shot uses the gun's ADS scales - the player's
 // third-person shoulder ADS cone (no parts / perks / first-person share); moving / crouched / bloom as for every shot.
 if(!player){
  if(npcAds){const bool sniper=snipers.contains(weapon);result.baseScale=adsBaseScale(weapon,sniper);result.maxScale=adsMaxScale(weapon,sniper);}
  return result;
 }
 auto& tuned=result.gun;
 tuned.movement=hazeSkill::movementSpread(weapon,tuned.movement);
 if(!parts.neutral()){
  tuned.spread*=parts.multiplier(hazeMods::Field::spread);
  tuned.recovery*=parts.multiplier(hazeMods::Field::recovery);
  tuned.maximum=std::max(tuned.spread,tuned.maximum*parts.multiplier(hazeMods::Field::maxSpread));
  tuned.bloom*=parts.multiplier(hazeMods::Field::bloom);
 }
 tuned.spread*=perks.base;tuned.maximum*=perks.maximum;tuned.recovery*=perks.recovery;
 if(ads){
  const bool sniper=player&&parts.cls?*parts.cls==4:snipers.contains(weapon);   // R4: the effective class
  result.baseScale=adsBaseScale(weapon,sniper);   // pack STAT / base gun row
  result.maxScale=adsMaxScale(weapon,sniper);
  result.maxScale*=parts.multiplier(hazeMods::Field::adsMaxSpread);
  result.baseScale*=perks.adsBase;result.maxScale*=perks.adsMaximum;
 }
 return result;
}
inline std::pair<double,double> pelletCone(const hazeShotgun::ShotgunSpec& spec,float scale,const hazeMods::Modifiers& parts){
 return {spec.spreadHorizontal.value*scale*parts.multiplier(hazeMods::Field::pelletH),
         spec.spreadVertical.value*scale*parts.multiplier(hazeMods::Field::pelletV)};
}
inline bool playerAiming(RE::TESObjectWEAP* weapon){
 const auto camera=RE::PlayerCamera::GetSingleton();
 return hazeADS::isAiming(weapon->GetFormID())&&camera&&(camera->IsInThirdPerson()||camera->IsInFirstPerson());
}
inline double spreadTime(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
inline std::uint64_t bloomKey(RE::Actor* actor,RE::TESObjectWEAP* weapon){
 return (std::uint64_t(actor->GetFormID())<<32)|weapon->GetFormID();
}
// The HUD samples the next shot. It never creates or advances a bloom entry.
inline std::optional<float> previewSpread(RE::PlayerCharacter* actor,RE::TESObjectWEAP* weapon,bool withPellets=true){
 if(!ready.load(std::memory_order_acquire))return 0.f;
 const auto it=tuning.find(weapon);
 if(it==tuning.end())return 0.f;
 ufg::Bloom current;
 {
  std::unique_lock guard(bloomLock,std::try_to_lock);
  if(!guard.owns_lock())return std::nullopt;
  if(const auto found=bloom.find(bloomKey(actor,weapon));found!=bloom.end())current=found->second;
 }
 const bool ads=playerAiming(weapon);
 const auto parts=hazeModRuntime::activeFor(weapon);
 std::unique_lock perkGuard(hazeSkill::mutex,std::try_to_lock);
 if(!perkGuard.owns_lock())return std::nullopt;
 const auto perks=hazeSkill::spreadPerks(weapon,ads);
 const auto tuned=spreadTuning(weapon,it->second,parts,perks,true,ads);
 const float scale=mcm::spreadScale.load();
 const auto sample=current.sample(tuned.gun,spreadTime(),actor->IsSneaking(),actor->IsMoving(),tuned.baseScale,tuned.maxScale);
 float cone=sample.cone*scale*perks.cone;
 if(const auto spec=withPellets?warheadSpec(weapon,true):nullptr){   // the aim prediction wants the common cone only (R9 warhead)
  const auto [horizontal,vertical]=pelletCone(*spec,scale*(perks.cone*hazeSkill::pelletSpread(weapon)),parts);
  // The existing centered reticles are symmetric. Show the wider pellet axis.
  cone+=static_cast<float>(std::max(horizontal,vertical));
 }
 return cone;
}
// (1.0, S2): launch - no exception leaves the hook (HookGuard.h); calls the game function on through forwardLaunch
inline thread_local hazeHook::Forward<RE::ProjectileHandle*>* launchGuard=nullptr;
inline RE::ProjectileHandle* forwardLaunch(RE::ProjectileHandle* result,RE::Projectile::LaunchData& data){return hazeHook::mark<RE::ProjectileHandle*>(launchGuard,originalLaunch(result,data));}
// Haze (Haze_Arsenal.esp NPC_ 002200) shoots with her companion Archery
// (80 + 0.5 per player level, MerchantBridge also sets it as her base value) even before the engine re-reads her stats.
inline float npcArchery(RE::Actor* a){
 const float own=a->GetActorValue(RE::ActorValue::kArchery);
 static std::atomic<RE::TESNPC*> haze=nullptr;auto h=haze.load();
 if(!h)if(auto d=RE::TESDataHandler::GetSingleton()){h=d->LookupForm<RE::TESNPC>(0x2200,"Haze_Arsenal.esp");haze=h;}
 if(!h||a->GetActorBase()!=h)return own;
 const auto p=RE::PlayerCharacter::GetSingleton();
 return std::max(own,hazeNpc::companionArchery(p?p->GetLevel():1u));
}
inline RE::ProjectileHandle* launchBody(RE::ProjectileHandle* result,RE::Projectile::LaunchData& data){
 if(npcLaunchGate&&data.shooter&&!npcLaunchGate(data.shooter->As<RE::Actor>(),data.weaponSource,data.ammoSource)){*result=RE::ProjectileHandle{};return result;}
 auto a=data.shooter?data.shooter->As<RE::Actor>():nullptr;
 if(a==RE::PlayerCharacter::GetSingleton())hazeThreadProbe::sample(hazeThreadProbe::launch);   // (G21-F03)
 const auto spec=data.weaponSource?warheadSpec(data.weaponSource,a==RE::PlayerCharacter::GetSingleton()):nullptr;   // R9
 if(spec&&a==RE::PlayerCharacter::GetSingleton()&&
    (!ready.load(std::memory_order_acquire)||!playerShotgunLaunchGate||
     !playerShotgunLaunchGate(data.weaponSource,data.ammoSource))){
  // Gate before generic fallbacks: missing tuning or unregistered ammo must
  // never turn a player's owned shotgun into a vanilla crossbow launch.
  *result=RE::ProjectileHandle{};return result;
 }
 if(!ready.load(std::memory_order_acquire)||!data.weaponSource||!data.ammoSource||!combat::bullets.contains(data.ammoSource))return forwardLaunch(result,data);
 auto it=tuning.find(data.weaponSource);if(it==tuning.end())return forwardLaunch(result,data);
 if(!a)return forwardLaunch(result,data);
 const unsigned pelletCount=spec?hazeShotgun::launchPellets(spec->pellets,a==RE::PlayerCharacter::GetSingleton(),
     a==RE::PlayerCharacter::GetSingleton()?shotReceipt():ufg::ShotReceipt{},data.weaponSource->GetFormID(),data.ammoSource->GetFormID()):1;
 if(spec&&(!pelletCount||!featureReadyFor(data.weaponSource,spec,pelletCount)||data.enchantItem||data.poison||data.spell)){
  // Prototype pellets deliberately have no copied spell/enchant/poison payload.
  // Never turn an unsupported payload into eight enchantment applications.
  static std::atomic_uint unsupported=0;if(++unsupported<=3)SKSE::log::error("Shotgun launch blocked: hooks/schema/payload unsupported gun={:08X}",data.weaponSource->GetFormID());
  *result=RE::ProjectileHandle{};return result;
 }
 const bool playerShot=a==RE::PlayerCharacter::GetSingleton();
 const bool adsShot=playerShot&&playerAiming(data.weaponSource);
 const bool npcGunShot=!playerShot&&npcAimPoint&&npcAimPoint(a).has_value();   // an NPC gun AI shot
 // Parts of the modified gun in the player's hand (neutral for anything else).
  const auto parts=playerShot?hazeModRuntime::activeFor(data.weaponSource):hazeMods::Modifiers{};
  // R6: the player's fire-time distance falloff - the class default when the instance class changed, else the
  // gun's own; falloff parts on top (no base: none, D6). Recorded with the projectile (pellets: in their group).
  const float falloffStartPct=parts.percent[static_cast<std::size_t>(hazeMods::Field::falloffStart)],falloffEndPct=parts.percent[static_cast<std::size_t>(hazeMods::Field::falloffEnd)];
  bool shotFalloffSet=false;std::optional<hazeShotgun::FalloffSpec> shotFalloff;
  if(playerShot){
   const bool changed=hazeInstance::classChanged(parts.cls,static_cast<unsigned>(hazeSkill::formType(data.weaponSource))-1u);
   if(changed||hazeInstance::partsTouchFalloff(falloffStartPct,falloffEndPct,parts.falloffMinAdd)){
    std::optional<hazeShotgun::FalloffSpec> own;if(const auto f=distanceFalloffs.find(data.weaponSource);f!=distanceFalloffs.end())own=*f->second;
    shotFalloff=hazeInstance::withParts(changed?hazeInstance::classFalloff(*parts.cls):own,falloffStartPct,falloffEndPct,parts.falloffMinAdd);shotFalloffSet=true;
   }
  }
 const float criticalDamage=data.weaponSource->criticalData.damage*data.weaponSource->criticalData.prcntMult*parts.multiplier(hazeMods::Field::criticalBase);
  const auto perkSpread=playerShot?hazeSkill::spreadPerks(data.weaponSource,adsShot):hazeSkill::SpreadPerks{};
  const auto tuned=spreadTuning(data.weaponSource,it->second,parts,perkSpread,playerShot,adsShot,npcGunShot);
  const float speedScale=ufg::projectileSpeedScale(it->second.projectileSpeed,parts.multiplier(hazeMods::Field::projectileSpeed));   // (parts: player only)
  const double now=spreadTime();float cone;
 // an NPC gun AI shot always has the
 // gun's third-person shoulder ADS maximum cone (maximum x ADS max scale; crouched / moving factors as the player's), no bloom.
 // x the NPC's Archery (0 = 133 %, 50 = 100 %, 100 = 66 % of the MCM-scaled cone; hazeNpc::archerySpread)
 if(npcGunShot)cone=tuned.gun.maximum*tuned.maxScale*(a->IsSneaking()?tuned.gun.crouch:1.f)*(a->IsMoving()?tuned.gun.movement:1.f)
   *hazeNpc::archerySpread(npcArchery(a));   // npcArchery
 else{std::scoped_lock guard(bloomLock);if(bloom.size()>512)std::erase_if(bloom,[now](const auto& row){return now-row.second.time>30;});
   cone=bloom[bloomKey(a,data.weaponSource)].fire(tuned.gun,now,a->IsSneaking(),a->IsMoving(),tuned.baseScale,tuned.maxScale);}
 thread_local std::mt19937 random(std::random_device{}());std::uniform_real_distribution<float> unit(0.f,1.f);
 const float commonMcmSpread=mcm::spreadScale.load();
 cone*=commonMcmSpread;
 cone*=perkSpread.cone;
 if(!playerShot&&npcSpreadScale)cone*=npcSpreadScale(a);
 // Every Haze gun uses the camera-center ray, including all third-person
 // snipers. ADS factors above affect only this common cone; pellet fan-out
 // below remains independent. No special SmoothCam 3D trajectory exists.
#ifdef HAZE_SHOTGUN_TRACE
 const auto incomingPitch=data.angleX,incomingYaw=data.angleZ;
#endif
 const auto main=RE::Main::GetSingleton();
 const bool equippedOnMain=main&&main->threadID==GetCurrentThreadId()&&
     a->GetEquippedObject(false)==data.weaponSource;
 // an NPC gun AI shot leaves from the muzzle of the gun the NPC holds (same checks: within 96 of the engine origin, not
 // through a wall), as the player's does.
 const auto muzzle=equippedOnMain?(playerShot?hazeMuzzle::point(a,data.weaponSource):npcGunShot?hazeMuzzle::npcPoint(a,data.weaponSource):std::nullopt):std::nullopt;
 // A missing/deferred left marker never falls back to the right-hand barrel.
 if(playerShot&&hazeAkimbo::weapon(data.weaponSource->GetLocalFormID())&&
    hazeAkimbo::leftFor(data.weaponSource->GetFormID())&&!muzzle){
  *result=RE::ProjectileHandle{};return result;
 }
 const auto geometry=hazeAim::refresh(data,*a,muzzle);
 const auto& aim=geometry.aim;
 // (MCM [AimPredict]): the player's shot uses the pre-rolled pair the predicted aim point showed (akimbo: fresh).
 float drawU=unit(random),drawV=unit(random);
 hazeAimPredict::draw(playerShot&&hazeAimPredict::enabled.load(std::memory_order_relaxed)&&!hazeAkimbo::weapon(data.weaponSource->GetLocalFormID()),drawU,drawV);
 float basePitch=aim?aim->pitch:data.angleX,baseYaw=aim?aim->yaw:data.angleZ;
 // an NPC gun AI shot aims from its origin at the target's chest (the engine's crossbow angles were off).
 if(!playerShot&&npcAimPoint)if(const auto p=npcAimPoint(a)){
  const auto& o=geometry.origin;
  if(const auto d=ufg::aim::angles(ufg::aim::Vec{p->x-o.x,p->y-o.y,p->z-o.z})){
   static unsigned npcAimLogs=0;
   if(hazeDiagOn() &&npcAimLogs<24){++npcAimLogs;const auto ap=a->GetPosition();
    HAZE_DIAG_INFO("Haze NPC aim actor={:08X} {} origin=({:.0f},{:.0f},{:.0f}) from actor engine=({:.3f},{:.3f}) aimed=({:.3f},{:.3f}) range={:.0f} cone={:.2f} archery={:.0f}",
     a->GetFormID(),geometry.usesMuzzle?"muzzle":geometry.why,o.x-ap.x,o.y-ap.y,o.z-ap.z,basePitch,baseYaw,d->first,d->second,(*p-o).Length(),cone,
     npcArchery(a));}
   basePitch=d->first;baseYaw=d->second;
  }
 }
 auto angles=ufg::spreadAngles(basePitch,baseYaw,cone,drawU,drawV);
 // (recoil type): first-person ADS / scope overlay with the predicted aim point - the shot keeps a random
 // spread of the gun's share of the normal one (HazeADS [FirstPersonSpreadMultiplier] / STAT ads_fp_spread_mult; hip and
 // shoulder aim: 100 %); its direction then kicks the view (AimPredict::kick).
 if(playerShot&&hazeAimPredict::enabled.load(std::memory_order_relaxed)&&hazeAimPredict::weapon.load(std::memory_order_relaxed)==data.weaponSource->GetFormID()&&
    !hazeAkimbo::weapon(data.weaponSource->GetLocalFormID())){
  const float cp=aim?aim->pitch:data.angleX,cy=aim?aim->yaw:data.angleZ;
  float dp=angles.first-cp,dy=angles.second-cy;if(dy>3.14159265f)dy-=6.2831853f;else if(dy<-3.14159265f)dy+=6.2831853f;
  float r=std::clamp(adsFirstPersonScale(data.weaponSource),0.f,1.f);   // per gun (was MCM fAdsSpread)
  // folded sights aiming through the gun's own (default) sight - no first-person ADS bonus.
  if(r<1.f)if(const auto* pg=hazeRegistry::packModel(data.weaponSource))if(const auto a=std::atomic_load(&hazeModRuntime::published);
     a&&a->weapon==data.weaponSource->GetFormID()&&hazePack::basicSightFolded(*pg,a->looks,a->visual,a->folded)){
   static unsigned foldLogs=0;if(hazeDiagOn() &&foldLogs++<8)SKSE::log::info("ADS spread: sights folded on the default sight - first-person share {:.2f} -> 1",r);
   r=1.f;}
  angles.first=cp+dp*r;angles.second=cy+dy*r;
 }
 struct Restore {
  RE::Projectile::LaunchData& d;
  RE::NiPoint3 origin;
  float x,z;
  bool aim,hit,force;
  RE::TESObjectREFR* target;
  ~Restore(){d.origin=origin;d.angleX=x;d.angleZ=z;d.autoAim=aim;d.alwaysHit=hit;d.forceConeOfFire=force;d.desiredTarget=target;}
 } restore{data,data.origin,data.angleX,data.angleZ,data.autoAim,data.alwaysHit,data.forceConeOfFire,data.desiredTarget};
 data.origin=geometry.origin;
 std::shared_ptr<PelletGroup> group;
 if(spec){
  // A new player shell starts the cooldown of targets the previous shell procced
  // (Counter Blast marker), before any of its own pellets can hit.
  if(a==RE::PlayerCharacter::GetSingleton())hazeSkill::flushCounterMarks(false);
  group=std::make_shared<PelletGroup>();group->spec=spec;group->converted=spec==&hazeShotgun::classWarhead;group->pelletCount=pelletCount;
  group->falloff=spec->falloff;if(playerShot)if(const auto f=hazeInstance::withParts(spec->falloff,falloffStartPct,falloffEndPct,parts.falloffMinAdd))group->falloff=*f;   // R6
  // these assignments had been swallowed by the R6 comment above since (every shell mismatched).
  group->weapon=data.weaponSource->GetFormID();group->ammo=data.ammoSource->GetFormID();group->shooter=a->GetFormID();group->origin=data.origin;
#ifdef HAZE_SHOTGUN_TRACE
  if(a==RE::PlayerCharacter::GetSingleton()){
   const auto serial=++traceShells;if(serial<=6)group->traceShell=serial;
  }
#endif
 }
 const float pelletMcmSpread=spec?mcm::spreadScale.load():1.f;
  const float pelletSpreadScale=spec?pelletMcmSpread*(playerShot?perkSpread.cone*hazeSkill::pelletSpread(data.weaponSource):1.f):1.f;
  const auto [pelletH,pelletV]=spec?pelletCone(*spec,pelletSpreadScale,parts):std::pair{0.,0.};
#ifdef HAZE_SHOTGUN_TRACE
 if(group&&group->traceShell){
  const auto r=shotReceipt();
  HAZE_DIAG_INFO("ShotgunTrace shell={} token={} gun={:08X} ammo={:08X} expected={} base={} horizontalHalfDegrees={:.4f} verticalHalfDegrees={:.4f} pelletScale={:.6f} pelletMcmScale={:.6f} commonMcmScale={:.6f} commonConeDegrees={:.4f} aimBridge={} precision={} origin=({:.3f},{:.3f},{:.3f}) incomingPitch={:.6f} incomingYaw={:.6f} centerPitch={:.6f} centerYaw={:.6f}",
   group->traceShell,r.token,group->weapon,group->ammo,pelletCount,spec->pellets.value,
   spec->spreadHorizontal.value,spec->spreadVertical.value,pelletSpreadScale,pelletMcmSpread,commonMcmSpread,cone,
   aim.has_value(),false,data.origin.x,data.origin.y,data.origin.z,incomingPitch,incomingYaw,angles.first,angles.second);
 }
#endif
 auto setPelletAngles=[&](RE::Projectile::LaunchData& pellet){
   auto offset=hazeShotgun::spreadOffset({pelletH},{pelletV},unit(random),unit(random));
  pellet.angleX=angles.first+static_cast<float>(offset?offset->verticalRadians:0.);
  pellet.angleZ=angles.second+static_cast<float>(offset?offset->horizontalRadians:0.);
 };
 data.angleX=angles.first;data.angleZ=angles.second;data.autoAim=false;data.alwaysHit=false;data.forceConeOfFire=false;data.desiredTarget=nullptr;
 // Private soundless copies leave shared ammo/AA12 untouched. Children inherit
 // this projectile; weapon/ammo provenance and impact effects remain intact.
 struct RestoreProjectile {RE::Projectile::LaunchData& d;RE::BGSProjectile* original;~RestoreProjectile(){d.projectileBase=original;}} restoreProjectile{data,data.projectileBase};
 if(spec&&hazeShotgunAudio::fireOnly(data.weaponSource->GetLocalFormID()))
  for(unsigned i=0;i<2;++i)
   if(data.projectileBase==audibleShellProjectiles[i]&&fireOnlyShellProjectiles[i]){data.projectileBase=fireOnlyShellProjectiles[i];break;}
 if(spec)setPelletAngles(data);
 const auto requestedPrimaryX=data.angleX,requestedPrimaryZ=data.angleZ;
#ifdef HAZE_SHOTGUN_TRACE
 unsigned traceCreated=0,traceRegistered=0;
#endif
 if(equippedOnMain){
  hazeMuzzle::commit(a,data.weaponSource,geometry.usesMuzzle);
  static unsigned startLogs=0;   // every player shot's start and its reason (40 per session)
  if(hazeDiagOn() &&playerShot&&startLogs<40){
   ++startLogs;const auto c=RE::PlayerCamera::GetSingleton();
   HAZE_DIAG_INFO("Shot start: gun={:08X} view={} {} (gap {:.1f}) ads={} sneak={} aim distance {:.0f} (own collision passed {})",data.weaponSource->GetFormID(),
    c&&c->currentState?static_cast<int>(c->currentState->id):-1,geometry.why,geometry.gap,hazeADS::aimedWeapon.load(std::memory_order_relaxed)==data.weaponSource->GetFormID(),
    a->IsSneaking(),geometry.aimDistance,geometry.selfSkips);
  }
  static unsigned muzzleLogs=0;
  if(hazeDiagOn() &&muzzle&&muzzleLogs<6){
   ++muzzleLogs;
   const auto d=geometry.origin-restore.origin;
   HAZE_DIAG_INFO("Haze muzzle trial: gun={:08X} applied={} offset=({:.2f},{:.2f},{:.2f})",
    data.weaponSource->GetFormID(),geometry.usesMuzzle,d.x,d.y,d.z);
  }
 }
 auto out=forwardLaunch(result,data);
 // Pin the successful launch once. A weak handle can become invalid between
 // repeated get() calls when a close-range projectile is processed on a worker.
 // Keep the primary alive through sibling registration/receipt bookkeeping.
 const auto primary=out?out->get():RE::NiPointer<RE::Projectile>{};
 if(!primary&&equippedOnMain&&geometry.usesMuzzle)hazeMuzzle::commit(a,data.weaponSource,false);
 if(primary){
#ifdef HAZE_SHOTGUN_TRACE
  ++traceCreated;
#endif
  primary->GetProjectileRuntimeData().flags.set(RE::Projectile::Flags::kDestroyAfterHit);
  auto record=[&](RE::ProjectileHandle& handle,RE::FormID parent,unsigned index,float requestedX,float requestedZ){
   auto projectile=handle.get();if(!projectile)return;
   if(speedScale!=1.f)scaleProjectileSpeed(projectile.get(),speedScale);   // every projectile of the shot
   if(group&&matchesPellet(*group,projectile.get(),data.weaponSource,a)){
    {std::scoped_lock guard(pelletLock);pellets[projectile->GetFormID()]={handle,group,index};}
#ifdef HAZE_SHOTGUN_TRACE
    ++traceRegistered;
#endif
    if(a==RE::PlayerCharacter::GetSingleton()){
     if(parent)hazeSkill::siblingLaunched(projectile.get(),parent);
     else hazeSkill::launched(projectile.get(),data.weaponSource,hazeSkill::loadedRounds?hazeSkill::loadedRounds():-1,group->xp,group->pelletCount,adsShot,criticalDamage);
    }
   }else if(!group&&a==RE::PlayerCharacter::GetSingleton())
    hazeSkill::launched(projectile.get(),data.weaponSource,hazeSkill::loadedRounds?hazeSkill::loadedRounds():-1,{},0,adsShot,criticalDamage);
   if(a==RE::PlayerCharacter::GetSingleton()){
    {
     // R9: pellet_damage (pct) scales the pellets of a converted instance only (fire-time, like the damage part).
     const float d=hazeMods::damageMultiplier(static_cast<float>(data.weaponSource->GetAttackDamage()),data.ammoSource->GetRuntimeData().data.damage,parts)*
         (group&&group->converted?parts.multiplier(hazeMods::Field::pelletDamage):1.f);const auto key=projectile->GetHandle().native_handle();
     std::scoped_lock guard(partDamageLock);
     if(partDamage.size()>256)std::erase_if(partDamage,[now](const auto& e){return now-e.second.time>30;});
     if(d!=1.f||(!group&&shotFalloffSet)){auto& e=partDamage[key];e={d,data.weaponSource->GetFormID(),now};if(!group&&shotFalloffSet){e.falloffSet=true;e.falloff=shotFalloff;}}   // R6
     else partDamage.erase(key);
    }
    auto actual=projectile->GetProjectileRuntimeData().ammoSource;
    std::scoped_lock guard(receiptLock);receipt.observe(data.weaponSource->GetFormID(),actual?actual->GetFormID():0);
    if(group&&!matchesPellet(*group,projectile.get(),data.weaponSource,a))receipt.mismatch=true;
   }
#ifdef HAZE_SHOTGUN_TRACE
   if(group&&group->traceShell){
    HAZE_DIAG_INFO("ShotgunTrace created shell={} pellet={} projectile={:08X} parent={:08X} requestedPitch={:.6f} requestedYaw={:.6f} registered={} actualWeapon={:08X} actualAmmo={:08X}",
     group->traceShell,index,projectile->GetFormID(),parent,requestedX,requestedZ,
     matchesPellet(*group,projectile.get(),data.weaponSource,a),
     projectile->GetProjectileRuntimeData().weaponSource?projectile->GetProjectileRuntimeData().weaponSource->GetFormID():0,
     projectile->GetProjectileRuntimeData().ammoSource?projectile->GetProjectileRuntimeData().ammoSource->GetFormID():0);
    traceFlight(projectile.get(),{group,index},"launch");
   }
#endif
  };
  record(*out,0,0,requestedPrimaryX,requestedPrimaryZ);
  // Weapon.Fire stays one call, engine numProjectiles stays one. Additional
  // pellets enter the original projectile launcher directly, so inventory,
  // gun sound, graph events, bloom and recoil are never repeated per pellet.
  if(spec){
   const auto parent=primary->GetFormID();
   for(unsigned i=1;i<group->pelletCount;++i){
    RE::Projectile::LaunchData child=data;setPelletAngles(child);
    const auto requestedChildX=child.angleX,requestedChildZ=child.angleZ;
    RE::ProjectileHandle handle;auto launched=originalLaunch(&handle,child);
    const auto sibling=launched?launched->get():RE::NiPointer<RE::Projectile>{};
    if(sibling){
     sibling->GetProjectileRuntimeData().flags.set(RE::Projectile::Flags::kDestroyAfterHit);
     record(*launched,parent,i,requestedChildX,requestedChildZ);++launches;
#ifdef HAZE_SHOTGUN_TRACE
     ++traceCreated;
#endif
    }
   }
  }
  if(a==RE::PlayerCharacter::GetSingleton()){
   auto actual=primary->GetProjectileRuntimeData().ammoSource;
   {std::scoped_lock guard(receiptLock);if(receipt.confirmed(receipt.token))receiptLaunchTime=now;}
   static std::atomic_uint silverLogs=0;
   if(data.ammoSource==silver&&++silverLogs<=5)HAZE_DIAG_INFO("Silver launch declared={:08X} actual={:08X} projectile={:08X}",data.ammoSource->GetFormID(),actual?actual->GetFormID():0,data.projectileBase?data.projectileBase->GetFormID():0);
  }
  auto n=++launches;if(n<=5)HAZE_DIAG_INFO("Spread gun={:08X} ammo={:08X} coneDegrees={:.4f} pitchDelta={:.6f} yawDelta={:.6f}",data.weaponSource->GetFormID(),data.ammoSource->GetFormID(),cone,angles.first-restore.x,angles.second-restore.z);
  if(a==RE::PlayerCharacter::GetSingleton()&&recoilCallback)recoilCallback(data.weaponSource,it->second.recoil);
  // a shot that did not leave from the muzzle (no muzzle point, farther than 96,
  // obstructed, close target) starts at the engine origin on the NPC's shoulder - no flash there (the round still flies).
  if(npcGunShot&&equippedOnMain&&npcFlashCallback){
   if(geometry.usesMuzzle)npcFlashCallback(a,restoreProjectile.original,geometry.origin,basePitch,baseYaw);
   else{static std::atomic_uint npcFlashSkips=0;if(++npcFlashSkips<=8)HAZE_DIAG_INFO("Haze NPC muzzle flash skipped actor={:08X} why={} (shot not from the muzzle)",a->GetFormID(),geometry.why);}
  }
 }
#ifdef HAZE_SHOTGUN_TRACE
 if(group&&group->traceShell){
  const auto r=shotReceipt();
  HAZE_DIAG_INFO("ShotgunTrace summary shell={} expected={} created={} registered={} receiptLaunches={} mismatch={} confirmed={} primaryRequestedPitch={:.6f} primaryRequestedYaw={:.6f}",
   group->traceShell,pelletCount,traceCreated,traceRegistered,r.launches,r.mismatch,r.confirmed(r.token),requestedPrimaryX,requestedPrimaryZ);
 }
#endif
 return out;
}
inline RE::ProjectileHandle* launch(RE::ProjectileHandle* result,RE::Projectile::LaunchData& data){return hazeHook::run<RE::ProjectileHandle*>("launch",launchGuard,[&]{return launchBody(result,data);},[&]{return originalLaunch(result,data);});}
// (1.0, S2): impacts - no exception leaves the hook (HookGuard.h); calls the game function on through forwardImpacts
inline thread_local hazeHook::Forward<bool>* impactsGuard=nullptr;
inline bool forwardImpacts(RE::ArrowProjectile* p){return hazeHook::mark<bool>(impactsGuard,originalImpact(p));}
// (armour sparks / blood in front of the muzzle on a close-but-not-point-blank hit; diag log
// 05:04, Saiga-12 pellets: hitPos-target 8-130 but projectile-hitPos 200-430, i.e. the bullet was still one frame step behind
// the contact when the engine processed the impact). A Haze bullet covers 200-450 units per frame (vanilla arrows ~60) and the
// impact effect is placed from the projectile's own position - just past the muzzle at close range.
// (on): the
// move used ImpactData.desiredTargetLoc, which is not the contact - the 12-16 22:13 log moved every bullet by exactly 42 units
// and the hit log still had projectile-hitPos 78-539. Removed. Now, for a hit on an actor only (walls and ground as vanilla):
//  1. before the engine processes the impacts, the bullet moves along its own flight line to the depth of the hit actor
//     (the hit node, or the actor's 3D centre), 16 units short of it;
//  2. in the hit itself (hitBody), to the engine's exact hit position, 8 units back along the flight.
// A Haze bullet is destroyed on its hit (it never flies on); the hit data (position, damage) is untouched.
// (12-17 00:03 log: the hit at life 0.060 with the bullet 128 from the shooter, ProcessImpacts only at life 0.176 with
// the bullet already at the body): the engine handles an actor hit when it registers the impact (AddImpact, vfunc 0xBD, with
// the contact point), frames before ProcessImpacts. The bullet now moves to that contact in AddImpact, before the engine
// call; step 1 (ProcessImpacts) is removed - it came too late and pushed the bullet into the body. Step 2 stays (no-op now).
inline constexpr float impactSnapBack=16.f,impactSnapMin=16.f,impactSnapMax=2500.f,hitSnapBack=8.f;
inline std::atomic_uint impactSnapLogs{0},hitSnapLogs{0};
inline RE::NiPoint3 flightDir(RE::Projectile* p){
 auto v=p->GetProjectileRuntimeData().linearVelocity;const float l=v.Length();
 return std::isfinite(l)&&l>1e-3f?v*(1.f/l):RE::NiPoint3{};
}
inline void placeBullet(RE::Projectile* p,const RE::NiPoint3& to){p->data.location=to;if(auto node=p->Get3D()){node->local.translate=to;node->world.translate=to;}}
using AddImpactFn=void(RE::ArrowProjectile*,RE::TESObjectREFR*,const RE::NiPoint3&,const RE::NiPoint3&,RE::hkpCollidable*,std::int32_t,std::uint32_t);
inline REL::Relocation<AddImpactFn*> originalAddImpact;
inline thread_local hazeHook::Done* addImpactGuard=nullptr;
inline void forwardAddImpact(RE::ArrowProjectile* p,RE::TESObjectREFR* ref,const RE::NiPoint3& at,const RE::NiPoint3& v,RE::hkpCollidable* c,std::int32_t a6,std::uint32_t a7){
 hazeHook::mark(addImpactGuard);originalAddImpact(p,ref,at,v,c,a6,a7);
}
inline void addImpactBody(RE::ArrowProjectile* p,RE::TESObjectREFR* ref,const RE::NiPoint3& at,const RE::NiPoint3& v,RE::hkpCollidable* c,std::int32_t a6,std::uint32_t a7){
 if(p&&ref&&ref->As<RE::Actor>()&&spentBullet(p)&&std::isfinite(at.x)&&std::isfinite(at.y)&&std::isfinite(at.z)&&!(at.x==0.f&&at.y==0.f&&at.z==0.f)){
  auto dir=v;const float l=dir.Length();dir=std::isfinite(l)&&l>1e-3f?dir*(1.f/l):flightDir(p);
  const auto from=p->GetPosition();const float gap=from.GetDistance(at);
  if(dir.Length()>.5f&&std::isfinite(gap)&&gap>=impactSnapMin&&gap<=impactSnapMax){
   placeBullet(p,at-dir*hitSnapBack);
   if(hazeDiagOn()&&impactSnapLogs.fetch_add(1,std::memory_order_relaxed)<400)   // 40 -> 400 (the 12-18 test ran past 40)
    SKSE::log::info("Haze impact snap (test): projectile={:08X} actor={:08X} gap to contact {:.0f} -> {:.0f} at AddImpact life={:.3f}",
     p->GetFormID(),ref->GetFormID(),gap,hitSnapBack,p->GetProjectileRuntimeData().livingTime);
  }
 }
 forwardAddImpact(p,ref,at,v,c,a6,a7);
}
inline void addImpact(RE::ArrowProjectile* p,RE::TESObjectREFR* ref,const RE::NiPoint3& at,const RE::NiPoint3& v,RE::hkpCollidable* c,std::int32_t a6,std::uint32_t a7){
 hazeHook::runVoid("addImpact",addImpactGuard,[&]{addImpactBody(p,ref,at,v,c,a6,a7);},[&]{originalAddImpact(p,ref,at,v,c,a6,a7);});
}
// (on a heavy-armour NPC; 12-18 20:27 log: every bullet was at the contact
// at AddImpact and at the hit, yet the sparks were wrong): Core Impact Framework hooks the same collision slot (vfunc 0xBE,
// "OnArrowCollisionTemplate") after Haze, so it runs first and plays Sanguine Symphony's heavy-armour ExtraImpactData from
// the bullet where the engine left it - up to ~300 units short of the body at close range (the AddImpact move comes later,
// inside the engine call). Now, on an actor collision, the bullet first moves along its own flight to that body part
// (the cast's own actor contact, 8 back); AddImpact then still sets the exact contact. The front hook
// is put on top of the slot at session start, so the move runs before any other collision hook. No new log lines.
// (CTD "빛 테스트를 위해 npc에게 총알 격발했을 때"; crash 21:13:29 in TESHavokUtilities::FindCollidableRef from
// 's move, RDI = hkpAllCdPointTempCollector): the argument of this collision function is not a collidable but the
// contact collector of the cast (CommonLib names it hkpCollidable). read it as a body and crashed. Now the argument is
// used only when its vtable is one of the two contact collectors; the bullet then moves to the nearest actor contact ahead
// on its flight (8 back, as AddImpact does). Anything else: untouched.
inline const RE::hkpAllCdPointCollector* cdCollector(const void* x){
 if(!x)return nullptr;
 static const std::uintptr_t all=REL::Relocation<std::uintptr_t>{RE::VTABLE_hkpAllCdPointCollector[0]}.address(),
  temp=REL::Relocation<std::uintptr_t>{RE::VTABLE_hkpAllCdPointTempCollector[0]}.address();
 const auto vt=*static_cast<const std::uintptr_t*>(x);
 return vt&&(vt==all||vt==temp)?static_cast<const RE::hkpAllCdPointCollector*>(x):nullptr;
}
inline void collisionMove(RE::ArrowProjectile* p,const void* hits){
 if(!p||!spentBullet(p))return;
 auto c=cdCollector(hits);if(!c)return;
 const int n=c->hits.size();if(n<=0||n>64||!c->hits.data())return;
 const auto dir=flightDir(p);if(dir.Length()<.5f)return;
 const float scale=RE::bhkWorld::GetWorldScale();if(!(scale>0.f))return;
 const auto from=p->GetPosition();float best=impactSnapMax+1.f;RE::NiPoint3 at;
 for(int i=0;i<n;++i){
  const auto& h=c->hits.data()[i];if(!h.rootCollidableB)continue;
  auto ref=RE::TESHavokUtilities::FindCollidableRef(*h.rootCollidableB);if(!ref||!ref->As<RE::Actor>())continue;
  alignas(16) float q[4];_mm_store_ps(q,h.contact.position.quad);
  const RE::NiPoint3 pos{q[0]/scale,q[1]/scale,q[2]/scale};if(!std::isfinite(pos.x)||!std::isfinite(pos.y)||!std::isfinite(pos.z))continue;
  const float along=(pos-from).Dot(dir);
  if(std::isfinite(along)&&along>=impactSnapMin&&along<best){best=along;at=pos;}
 }
 if(best<=impactSnapMax)placeBullet(p,at-dir*hitSnapBack);
}
inline REL::Relocation<bool(*)(RE::ArrowProjectile*,RE::hkpCollidable*)> frontNext;
inline thread_local hazeHook::Forward<bool>* frontGuard=nullptr;
inline bool frontInstalled=false;
inline bool collisionFront(RE::ArrowProjectile* p,RE::hkpCollidable* hit){
 return hazeHook::run<bool>("collision front",frontGuard,[&]{collisionMove(p,hit);return hazeHook::mark<bool>(frontGuard,frontNext(p,hit));},[&]{return frontNext(p,hit);});
}
inline void installCollisionFront(){   // main thread, session start (after every plugin's data-loaded hooks)
 if(frontInstalled)return;frontInstalled=true;
 REL::Relocation<std::uintptr_t> vtable{RE::VTABLE_ArrowProjectile[0]};
 const auto current=reinterpret_cast<std::uintptr_t*>(vtable.address())[hazeRuntime::slot::arrowCollision];
 if(current==reinterpret_cast<std::uintptr_t>(&collision))return;   // Haze is already the first collision hook
 frontNext=vtable.write_vfunc(hazeRuntime::slot::arrowCollision,collisionFront);
}
inline void snapToHit(RE::Projectile* p,const RE::HitData& h){   // step 2, the exact hit position
 if(!p||!spentBullet(p)||!p->GetProjectileRuntimeData().flags.any(RE::Projectile::Flags::kDestroyAfterHit))return;
 const auto at=h.hitPosition;if(!std::isfinite(at.x)||!std::isfinite(at.y)||!std::isfinite(at.z)||(at.x==0.f&&at.y==0.f&&at.z==0.f))return;
 const auto dir=flightDir(p);if(dir.Length()<.5f)return;
 const auto from=p->GetPosition();const float gap=from.GetDistance(at);
 if(!std::isfinite(gap)||gap<impactSnapMin||gap>impactSnapMax)return;
 placeBullet(p,at-dir*hitSnapBack);
 if(hazeDiagOn()&&hitSnapLogs.fetch_add(1,std::memory_order_relaxed)<400)   // 40 -> 400
  SKSE::log::info("Haze hit snap (test): projectile={:08X} gap to hit position {:.0f} -> {:.0f}",p->GetFormID(),gap,hitSnapBack);
}
inline bool impactsBody(RE::ArrowProjectile* p){
 struct Restore{RE::Projectile* prior;bool shotgun;~Restore(){impactProjectile=prior;hazeCombatNotices::shotgunImpact=shotgun;}}
  restore{impactProjectile,hazeCombatNotices::shotgunImpact};
 impactProjectile=p;
 markHits(p);   // remember the actors this Haze bullet hit (corpse recovery guard)
 hazeCombatNotices::shotgunImpact=p&&(shotgunSpec(p->GetProjectileRuntimeData().weaponSource)!=nullptr||pelletGroup(p)!=nullptr);   // R9: converted pellets
#ifdef HAZE_SHOTGUN_TRACE
 const auto trace=pelletTrace(p);
 if(trace.group&&tracePhase(trace.group->traceImpacts,trace.index))traceFlight(p,trace,"impacts");
#endif
 return forwardImpacts(p);
}
inline bool impacts(RE::ArrowProjectile* p){return hazeHook::run<bool>("impacts",impactsGuard,[&]{return impactsBody(p);},[&]{return originalImpact(p);});}
// CIF supplies synchronous hit timing. Modify the SAME pending HitData
// exactly once; no ProcessHit replay, second health write, or actor task.
inline void locationHit(RE::HitData& h){
 hazeLocation::HitScope scope{&h};
 if(!scope.first||!ready.load()||!h.weapon||!combat::firearms.contains(h.weapon)||h.flags.any(RE::HitData::Flag::kBash,RE::HitData::Flag::kMeleeAttack,RE::HitData::Flag::kExplosion))return;
 auto target=h.target.get();auto shooter=h.aggressor.get();auto source=h.sourceRef.get();
 auto p=source?source->AsProjectile():nullptr;
 if(!p)p=impactProjectile; // thread-local, live only within the synchronous impact.
 if(!target||!p||shooter.get()!=RE::PlayerCharacter::GetSingleton())return;
 const auto& runtime=p->GetProjectileRuntimeData();
 if(runtime.weaponSource!=h.weapon||runtime.shooter.get().get()!=shooter.get())return;
 auto identity=ammoIdentities.find(runtime.ammoSource);if(identity==ammoIdentities.end())return;
 // Joins (or opens) this hit's condition snapshot; the Haze hit hook retires it.
 hazeHit::Scope conditions{h,target.get(),false,p->GetHandle().native_handle()};
 hazeHit::record(h,hazeHit::Stage::beforeLocation);
 const auto cls=identity->second.ammoClass;const bool silver=identity->second.silver;
 bool cqc=false;{std::scoped_lock guard(hazeSkill::mutex);cqc=hazeSkill::enabled()&&hazeSkill::cqcGlobal&&hazeSkill::cqcGlobal->value>=1.f;}
 // the held instance's class (class set) - its ammunition class may differ from the form's
 const auto heldClass=hazeModRuntime::activeFor(h.weapon).cls;
 const auto location=hazeLocation::apply(target.get(),h,p,cls,silver,cqc,true,heldClass&&*heldClass==cls);
 const auto s=hazeHit::current(h);
 if(s){
  s->locationKnown=location.applied;s->region=location.region;s->detail=location.detail;s->extra=location.extra;
  s->slots=location.slots;if(location.applied)s->locationFactor=location.factor;
 }
 // not joined to an open Haze hit (CIF wraps Haze): offer the result to the Haze hook that follows.
 if(!s||!s->terminal)hazeHit::offerCif(h,p->GetHandle().native_handle(),{.known=location.applied,.region=location.region,
  .detail=location.detail,.extra=location.extra,.slots=location.slots,.factor=location.factor});
 hazeSkill::locationResolved(h,location.applied&&location.region==hazeLocation::Region::head);   // (G21-F01)
 hazeHit::record(h,hazeHit::Stage::afterLocation);
 if(!location.applied||!std::isfinite(h.totalDamage)||h.totalDamage<=0)return;
 if(cls==5&&hazeLocation::debug::enabled.load()&&hazeLocation::debug::canDisplay()){
  unsigned index=0;auto shell=pelletGroup(p,&index);
  if(shell&&matchesPellet(*shell,p,h.weapon,shooter.get())){
   auto id=shell->diagnosticId.load();
   if(!id){auto candidate=hazeLocation::debug::nextShell.fetch_add(1);if(shell->diagnosticId.compare_exchange_strong(id,candidate))id=candidate;}
   hazeLocation::debug::count(id,target->GetFormID(),index,location.region);
  }
 }else if(location.debugSample)hazeLocation::debug::sample({cls,silver,location.region,location.armor});
 if(location.head)hazeCombatNotices::post(true,false,0,cls==5);
}
inline std::atomic_uint cifAdopted{0};
// Haze firearm hits enter the rest of the hit chain one at a time (HitOrder.h); 4 ms then unordered as before.
inline hazeHitOrder::Gate hitGate{std::chrono::milliseconds(4)};
// (1.0, S2): hit - no exception leaves the hook (HookGuard.h); calls the game function on through forwardHit
inline thread_local hazeHook::Done* hitGuard=nullptr;
inline void forwardHit(RE::Actor* target,RE::HitData& h){hazeHook::mark(hitGuard);originalHit(target,h);}
inline void hitBody(RE::Actor* target,RE::HitData& h){
 const auto cif=hazeHit::takeCif();   // always taken first, so an offer never outlives this invocation
 // A projectile impact may queue this call after HandleHits/ProcessImpacts
 // return. Keep attribution around the ACTUAL hit application, including the
 // original handler's DoDamage/KillImpl. Every hit starts isolated: nested
 // ordinary attacks must not inherit an outer firearm's receipt.
 hazeSkill::DirectDamageScope damageScope;
 if(ready.load(std::memory_order_acquire)&&h.flags.any(RE::HitData::Flag::kBash)){
  if(h.aggressor.get().get()==RE::PlayerCharacter::GetSingleton())hazeThreadProbe::sample(hazeThreadProbe::bash);   // (G21-F03)
  hazeSkill::bash(target,h);
 }
 if(!ready.load(std::memory_order_acquire)||!target||!h.weapon||!combat::firearms.contains(h.weapon)||h.flags.any(RE::HitData::Flag::kBash,RE::HitData::Flag::kMeleeAttack,RE::HitData::Flag::kExplosion)){forwardHit(target,h);return;}
 hazeHitOrder::Gate::Hold order{hitGate};   // held through originalHit and the Haze tail of this hit
 if(order.waited()){
  static std::atomic_uint waits{0},late{0};
  if(!order.ordered()){if(late.fetch_add(1,std::memory_order_relaxed)<8)SKSE::log::warn("Haze hit order: waited {} us, went on unordered (timeout) target={:08X}",order.waitedUs(),target->GetFormID());}
  else if(hazeDiagOn() &&waits.fetch_add(1,std::memory_order_relaxed)<24){const auto st=hitGate.stats();
   HAZE_DIAG_INFO("Haze hit order (test): waited {} us target={:08X} - hits={} waited={} timeouts={} max={} us",order.waitedUs(),target->GetFormID(),st.entered,st.waited,st.timedOut,st.maxWaitUs);}
 }
 // Engine/death callbacks may release the external owner of the actor. Hold
 // the exact HitData target through the original handler and synchronous tail.
 // An unresolved/mismatched handle still reaches the engine unchanged.
 const auto hitSession=hazeHit::session.load(std::memory_order_acquire);
 const auto targetLifetime=hazeHitLifetime::pinTarget(h.target,target,hitSession);
 if(!targetLifetime.current(hazeHit::session.load(std::memory_order_acquire))){
  static std::atomic_uint targetSkips{0};
  if(targetSkips.fetch_add(1,std::memory_order_relaxed)<4)SKSE::log::warn("Ballistic hit: target lifetime unavailable; original engine hit retained");
  forwardHit(target,h);return;
 }
 const auto hitTargetHandle=h.target.native_handle();
 // Take material from the projectile, never the currently equipped ammunition.
 auto source=h.sourceRef.get();auto p=source?source->AsProjectile():nullptr;
 if(!p)p=impactProjectile;
 auto aggressor=h.aggressor.get();
 if(!p||p->GetProjectileRuntimeData().weaponSource!=h.weapon||p->GetProjectileRuntimeData().shooter.get().get()!=aggressor.get()){
  if(++unresolvedHits<=5)SKSE::log::warn("Ballistic hit skipped: projectile identity unavailable weapon={:08X}",h.weapon->GetFormID());forwardHit(target,h);return;
 }
 auto ammo=p->GetProjectileRuntimeData().ammoSource;
 if(!ammo||!combat::bullets.contains(ammo)){forwardHit(target,h);return;}
 // Read-only per-hit condition snapshot. Terminal: retired here.
 const auto projectileHandle=p->GetHandle().native_handle();   // read before originalHit (marker join)
 hazeHit::Scope conditions{h,target,true,projectileHandle};
 if(auto s=hazeHit::current(h);s&&hazeHit::adopt(*s,cif)&&cifAdopted.fetch_add(1,std::memory_order_relaxed)<4)
  HAZE_DIAG_INFO("CIF location adopted (CIF before Haze) known={} region={}",s->locationKnown,static_cast<unsigned>(s->region));
 hazeHit::record(h,hazeHit::Stage::engine);
#ifdef HAZE_SHOTGUN_TRACE
 const auto trace=pelletTrace(p);
 if(trace.group&&tracePhase(trace.group->traceHits,trace.index))
  HAZE_DIAG_INFO("ShotgunTrace hit shell={} pellet={} projectile={:08X} target={:08X} weapon={:08X} engineDamage={:.4f}",
   trace.group->traceShell,trace.index,p->GetFormID(),target->GetFormID(),h.weapon->GetFormID(),h.totalDamage);
#endif
 auto identity=ammoIdentities.find(ammo);
 auto material=identity!=ammoIdentities.end()?(identity->second.silver?ufg::Material::silver:ufg::Material::standard):ufg::material(ammo==silver,silverKeyword&&ammo->HasKeyword(silverKeyword),standardBullets.contains(ammo));
 bool isSilver=material==ufg::Material::silver;
 // The legacy test dummy has Nord anatomy plus an undead keyword. Give that
 // one diagnostic actor the Draugr table, without changing any real NPC's race.
 auto damageRace=target->GetActorBase()==testUndead&&diagnosticUndeadRace?diagnosticUndeadRace:target->GetRace();
 auto matrix=ammoRaceMatrix.find(damageRace);
 const auto* rates=matrix==ammoRaceMatrix.end()?nullptr:&matrix->second;
 unsigned ammoClass=identity==ammoIdentities.end()?hazeAmmo::count:identity->second.ammoClass;
 float multiplier=ufg::ammoRaceRateLazy(rates,ammoClass,isSilver,[&]{
  auto i=races.find(damageRace);ufg::DamageRate race=i==races.end()?ufg::DamageRate{}:i->second;
  return ufg::damageRate(race,isSilver,vampireKeyword&&target->HasKeyword(vampireKeyword),undeadKeyword&&target->HasKeyword(undeadKeyword));
 });
 bool explicitRate=rates&&rates->get(ammoClass,isSilver).has_value();
 float before=h.totalDamage;
 if(!std::isfinite(before)||before<0){forwardHit(target,h);return;}
 h.totalDamage*=multiplier;++hits;
 // Damage part of a modified gun (fire-time value, once per projectile),.
 std::optional<std::optional<hazeShotgun::FalloffSpec>> shotFalloff;   // R6: a player bullet's fire-time falloff
 {std::scoped_lock guard(partDamageLock);if(auto it=partDamage.find(p->GetHandle().native_handle());it!=partDamage.end()){
  if(aggressor.get()==RE::PlayerCharacter::GetSingleton()&&h.weapon&&h.weapon->GetFormID()==it->second.weapon){h.totalDamage*=it->second.multiplier;if(it->second.falloffSet)shotFalloff=it->second.falloff;}
  partDamage.erase(it);}}
 // an NPC's Haze gun hit x its Archery (100 = +20 %, hazeNpc::archeryDamage). Only while the Archery
 // separation (Marksmanship edition) set the gun's skill to none - otherwise the engine's own Archery scaling already applies.
 if(aggressor&&aggressor.get()!=RE::PlayerCharacter::GetSingleton()&&h.weapon&&h.weapon->weaponData.skill==RE::ActorValue::kNone&&hazeRegistry::slotOf(h.weapon))
  h.totalDamage*=hazeNpc::archeryDamage(npcArchery(aggressor.get()));   // npcArchery
 const float raceAdjustedDamage=h.totalDamage;
 hazeHit::record(h,hazeHit::Stage::race);
 const bool playerHit=aggressor.get()==RE::PlayerCharacter::GetSingleton();
 const bool markerHit=playerHit&&!target->IsDead();   // hit marker: living targets only
 // (blood in front of the gun at mid-close range): where the engine says this player hit landed,
 // against the shooter, the target and the projectile itself. Test builds only, first 40 player hits.
 if(hazeDiagOn() &&playerHit){
  static std::atomic_uint bloodLogs{0};
  if(bloodLogs.fetch_add(1,std::memory_order_relaxed)<400){   // 40 -> 400 (12-18: the last, heavy-armour target was past the cap)
   const auto shooterAt=aggressor->GetPosition();const auto targetAt=target->GetPosition();const auto projectileAt=p->GetPosition();
   const auto d=[](const RE::NiPoint3& a,const RE::NiPoint3& b){return a.GetDistance(b);};
   HAZE_DIAG_INFO("Haze hit place (test): target={:08X} shooter-target={:.0f} hitPos-shooter={:.0f} hitPos-target={:.0f} projectile-shooter={:.0f} projectile-hitPos={:.0f} hitPos=({:.0f},{:.0f},{:.0f}) projectile=({:.0f},{:.0f},{:.0f}) life={:.3f}",
    target->GetFormID(),d(shooterAt,targetAt),d(h.hitPosition,shooterAt),d(h.hitPosition,targetAt),d(projectileAt,shooterAt),d(projectileAt,h.hitPosition),
    h.hitPosition.x,h.hitPosition.y,h.hitPosition.z,projectileAt.x,projectileAt.y,projectileAt.z,p->GetProjectileRuntimeData().livingTime);
  }
 }
 snapToHit(p,h);   // impact effects at the hit position (after the log above, which shows the gap before)
 const bool engineCritical=h.flags.any(RE::HitData::Flag::kCritical);
 const bool criticalPlayerHit=playerHit&&engineCritical&&!target->IsDead();
 // Allocate only for an eligible engine-critical hit in the installed notice backend.
 auto criticalReceipt=criticalPlayerHit&&hazeSkill::enabled()?std::make_shared<haze::marksmanship::CriticalNoticeReceipt>():nullptr;
 unsigned pelletIndex=0;auto shell=pelletGroup(p,&pelletIndex);
 if(shell&&!matchesPellet(*shell,p,h.weapon,aggressor.get()))shell.reset();
 // Shot key for future once-per-shot/target effects: shell sequence for a shotgun
 // shell, otherwise the projectile reference (bit 63 marks the namespace).
 const std::uint64_t shotKey=shell?shell->shot:(std::uint64_t{1}<<63)|p->GetFormID();
 hazeHit::recordShot(h,shotKey,shell?pelletIndex:0);
 if(shell&&aggressor){
  // Per-pellet physical damage, including the AMMO contribution already in
  // HitData. Never divide by N; only apply the configured distance falloff.
  // Match perk checks: current shooter/player -> target actor positions at hit
  // processing, not muzzle -> impact/bone. NPC shots use their actual shooter.
  const auto distance=(target->GetPosition()-aggressor->GetPosition()).Length();
  if(auto falloff=hazeShotgun::damageFalloff(shell->falloff,{distance}))h.totalDamage*=static_cast<float>(*falloff);   // R6: fire-time
 }else if(aggressor){
  // Same hit-time distance/ordering as shotguns. Applies once to the verified
  // projectile's weapon (both hands, both ammo materials, player or NPC).
  if(shotFalloff){if(*shotFalloff){const auto distance=(target->GetPosition()-aggressor->GetPosition()).Length();   // R6: fire-time (none: no falloff)
    if(auto falloff=hazeShotgun::damageFalloff(**shotFalloff,{distance}))h.totalDamage*=static_cast<float>(*falloff);}}
  else if(auto it=distanceFalloffs.find(h.weapon);it!=distanceFalloffs.end()){
   const auto distance=(target->GetPosition()-aggressor->GetPosition()).Length();
   if(auto falloff=hazeShotgun::damageFalloff(*it->second,{distance}))h.totalDamage*=static_cast<float>(*falloff);
  }
 }
 hazeHit::record(h,hazeHit::Stage::falloff);
 if(playerHit){hazeThreadProbe::sample(hazeThreadProbe::hit);hazeSkill::hit(target,h,p,isSilver,criticalReceipt);}   // probe: (G21-F03)
 hazeHit::record(h,hazeHit::Stage::perks);
 if(shell&&aggressor.get()==RE::PlayerCharacter::GetSingleton()&&!hazeSkill::enabled()&&
    shell->vanillaEligible.load()&&!target->IsDead()&&std::isfinite(h.totalDamage)&&h.totalDamage>0&&shell->xp->claim()){
  // Normal ranged hits use WEAP base attackDamage (not AMMO/final health loss)
  // as UseSkill's points argument. Calling the CURRENT virtual target keeps
  // other mods' hooks plus vanilla skill-use multipliers/ModSkillUse entries.
  // The fifth ABI argument is the original non-power-attack usage flag (0).
  // Only tracked pellets whose Populate originally had Archery can reach here;
  // prior CSF isolation is deliberately not undone on integration failure.
  using UseSkillFn=void(*)(RE::PlayerCharacter*,RE::ActorValue,float,RE::TESForm*,std::uint32_t);
  auto player=RE::PlayerCharacter::GetSingleton();
  auto table=*reinterpret_cast<std::uintptr_t**>(player);
  auto useSkill=reinterpret_cast<UseSkillFn>(table[0xf7]);
  if(useSkill)useSkill(player,RE::ActorValue::kArchery,static_cast<float>(h.weapon->GetAttackDamage()),h.weapon,0);
 }
 const bool logHit=hazePerf::sample(hazePerf::damageEvents);
 float health=logHit?target->GetActorValue(RE::ActorValue::kHealth):0;
#ifdef HAZE_DEVELOPMENT_COMMANDS
 if(!logHit&&target->GetActorBase()==testHuman)health=target->GetActorValue(RE::ActorValue::kHealth);
#endif
 forwardHit(target,h);
 // A synchronous engine callback can cross a load/reset boundary or nest
 // another hit. The actor stays pinned, but old-session UI/effects must stop.
 if(!targetLifetime.current(hazeHit::session.load(std::memory_order_acquire))||!hazeHit::current(h))return;
 // one marker per shot; any pellet to the head makes it a head hit. The location is the joined CIF
 // snapshot (CIF inside originalHit) or the adopted one (CIF wraps Haze).
 if(markerHit){
  const auto s=hazeHit::current(h);
  const bool head=s&&s->locationKnown&&s->region==hazeLocation::Region::head;
  if(head){static std::atomic_uint logged{0};if(logged.fetch_add(1,std::memory_order_relaxed)<8)SKSE::log::info("Hit marker head source={}",s->cif==hazeHit::Cif::adopted?"cif-before-haze":"joined");}
  hazeHitMarker::onHit(hitTargetHandle,shotKey,head,engineCritical);   // HitData's handle
 }
 // (G21-F01): a Sicario value still pending means no CIF location joined this hit (CIF absent or outermost).
 if(auto s=hazeHit::current(h);s&&s->sneakDamage.awaitingLocation()){
  static std::atomic_uint unresolved{0};
  if(unresolved.fetch_add(1,std::memory_order_relaxed)<8)HAZE_DIAG_INFO("Sicario head sneak unresolved: CIF location not joined (cif={}); body value kept",static_cast<unsigned>(s->cif));
 }
 // Perk-driven body-hit add-ons: no provider = one atomic load.
 if(playerHit&&hazeEffects::active())hazeEffects::afterHit(target,h,ammoClass);
 if(haze::marksmanship::criticalEngineNotice(criticalPlayerHit,engineCritical,h.totalDamage)&&haze::marksmanship::claimCriticalNotice(criticalReceipt))hazeSkill::notifyCritical();

#ifdef HAZE_DEVELOPMENT_COMMANDS
 auto base=target->GetActorBase();
 if(base==testHuman){std::scoped_lock guard(sampleLock);const char* reason=material!=ufg::Material::standard?"Use ordinary ammunition, not silver/unknown material":multiplier!=1.f?"Target multiplier is not 1.0":aggressor.get()!=RE::PlayerCharacter::GetSingleton()?"Hit was not from player":h.flags.any(RE::HitData::Flag::kCritical,RE::HitData::Flag::kSneakAttack)?"Critical or sneak hit excluded":nullptr;
 sample={target->GetHandle(),h.weapon->GetFormID(),health,reason==nullptr,ammo->GetFormID(),reason?reason:"Eligible ordinary body hit"};}

#endif
 // This call site precedes the final health write. Read settled HP on Wootest 3.
 if(logHit)HAZE_DIAG_INFO("Ballistic damage target={:08X} ammo={:08X} silver={} race={:08X} ammoClass={} matrix={} rate={:.3f} hitBefore={:.3f} raceAdjusted={:.3f} hitAfter={:.3f} healthAtHook={:.3f} sneak={} engineSneakParameter={:.3f} resolvedSneakMult={:.3f}",target->GetFormID(),ammo->GetFormID(),isSilver,damageRace?damageRace->GetFormID():0,ammoClass,explicitRate,multiplier,before,raceAdjustedDamage,h.totalDamage,health,h.flags.any(RE::HitData::Flag::kSneakAttack),h.sneakAttackBonus,h.bonusHealthDamageMult);
}
inline void hit(RE::Actor* target,RE::HitData& h){hazeHook::runVoid("hit",hitGuard,[&]{hitBody(target,h);},[&]{originalHit(target,h);});}
inline bool installPelletHook(){
#ifdef HAZE_BUILD_SE1597
 constexpr std::uint64_t populateID=hazeRuntime::populateID;   // H6 address table
 constexpr std::array<std::uint8_t,32> signature{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x30,0x49,0x8b,0xf9,0x49,0x8b,0xe8,0x48,0x8b,0xf2,0x48,0x8b,0xd9,0x48,0x85};
#else
 constexpr std::uint64_t populateID=hazeRuntime::populateID;   // H6 address table
 constexpr std::array<std::uint8_t,32> signature{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x30,0x49,0x8b,0xf1,0x49,0x8b,0xe8,0x48,0x8b,0xfa,0x48,0x8b,0xd9,0x48,0x85};
#endif
 REL::Relocation<std::uintptr_t> entry{REL::ID(populateID)};
 if(std::memcmp(reinterpret_cast<const void*>(entry.address()),signature.data(),signature.size())!=0){
  SKSE::log::error("Shotguns disabled: projectile HitData population signature changed ID={}",populateID);return false;
 }
 auto status=MH_CreateHook(reinterpret_cast<void*>(entry.address()),reinterpret_cast<void*>(&populateProjectile),reinterpret_cast<void**>(&originalPopulateProjectile));
 if(status!=MH_OK){SKSE::log::error("Shotguns disabled: projectile XP hook create unavailable status={}",static_cast<int>(status));return false;}
 status=MH_EnableHook(reinterpret_cast<void*>(entry.address()));
 if(status!=MH_OK){MH_RemoveHook(reinterpret_cast<void*>(entry.address()));SKSE::log::error("Shotguns disabled: projectile XP hook enable unavailable status={}",static_cast<int>(status));return false;}
 SKSE::log::info("Shotgun projectile HitData XP guard installed ID={}; eight pellets share one shell claim",populateID);return true;
}
inline bool install(){
 // Only the runtime declared by this DLL is admitted. Fail closed if a mod has
 // changed the call-site instruction shape. Preserve its existing call target.
 REL::Relocation<std::uintptr_t> call{REL::ID(hazeRuntime::hitID),hazeRuntime::hitOffset};
 if(*reinterpret_cast<std::uint8_t*>(call.address())!=0xe8){SKSE::log::error("Ballistics disabled: damage call site is not E8");return false;}
 auto status=MH_Initialize();if(status!=MH_OK&&status!=MH_ERROR_ALREADY_INITIALIZED)return false;
 REL::Relocation<std::uintptr_t> entry{REL::ID(hazeRuntime::launchID)};
 status=MH_CreateHook(reinterpret_cast<void*>(entry.address()),reinterpret_cast<void*>(&launch),reinterpret_cast<void**>(&originalLaunch));
 if(status!=MH_OK){SKSE::log::error("Ballistics disabled: launch hook create {}",static_cast<int>(status));return false;}
 status=MH_EnableHook(reinterpret_cast<void*>(entry.address()));
 if(status!=MH_OK){MH_RemoveHook(reinterpret_cast<void*>(entry.address()));return false;}
 SKSE::AllocTrampoline(32);originalHit=SKSE::GetTrampoline().write_call<5>(call.address(),hit);
 REL::Relocation<std::uintptr_t> vtable{RE::VTABLE_ArrowProjectile[0]};originalImpact=vtable.write_vfunc(hazeRuntime::slot::arrowImpact,impacts);
 originalCollision=vtable.write_vfunc(hazeRuntime::slot::arrowCollision,collision);
 originalAddImpact=vtable.write_vfunc(hazeRuntime::slot::arrowAddImpact,addImpact);
 originalProjectileUpdate=vtable.write_vfunc(hazeRuntime::slot::arrowUpdate,projectileUpdate);
 // Hook the actual Actor implementation so direct engine calls and virtual calls
 // both pass through the guard. Ordinary inventory changes still call the original.
 REL::Relocation<std::uintptr_t> actorTable{RE::VTABLE_Actor[0]};
 auto addEntry=reinterpret_cast<void**>(actorTable.address())[0x5a];
 status=MH_CreateHook(addEntry,reinterpret_cast<void*>(&addAmmo),reinterpret_cast<void**>(&originalAddAmmo));
 if(status==MH_OK){
  status=MH_EnableHook(addEntry);
  if(status!=MH_OK){
   MH_RemoveHook(addEntry); // Only our successfully created, inactive hook.
   originalAddAmmo=nullptr;
  }
 }
 if(status!=MH_OK)SKSE::log::error("Spent bullet inventory guard unavailable status={}",static_cast<int>(status));
 else SKSE::log::info("Spent bullet inventory guard installed; ground pickup disabled, impact cleanup and 15s flight cap");
 pelletHooksOK=installPelletHook(); // Optional feature failure never disables legacy guns.
 hooksOK=true;SKSE::log::info("Ballistics launch/damage hooks installed");return true;
}
// Load/revert/new game: closed hit-condition records of the old game are never adopted.
// a reload run to completion clears the accumulated bloom of that actor + gun.
inline void clearBloom(RE::FormID actor,RE::FormID weapon){std::scoped_lock guard(bloomLock);bloom.erase((std::uint64_t(actor)<<32)|weapon);}
inline void reset(){std::scoped_lock guard(bloomLock,sampleLock,receiptLock,pelletLock);bloom.clear();sample={};receipt={};pellets.clear();pelletPruneDue=0;comparisonHealth=0;comparisonWeapon=0;{std::scoped_lock partGuard(partDamageLock);partDamage.clear();}hazeHit::newSession();hazeHit::clearClosed();hazeEffects::reset();{std::scoped_lock markGuard(hitMarkLock);hitMarks.clear();}{std::scoped_lock speedGuard(speedLock);speedChecks.clear();speedPending.store(0);}}   // hit marks too; speed checks
inline void report(){SKSE::log::info("Haze ammo-race matrix: resolved={} ammoIdentities={}",ammoRaceMatrix.size(),ammoIdentities.size());SKSE::log::info("Ballistics: ready={} launches={} adjustedHits={} unresolvedHits={} recoveryBlocked={} spentCleaned={} corpseEvent={} corpseSweep={}",ready.load(),launches.load(),hits.load(),unresolvedHits.load(),recoveryBlocked.load(),spentCleaned.load(),corpse::eventRemoved.load(),corpse::sweepRemoved.load());
#ifdef HAZE_SHOTGUN_TRACE
 HAZE_DIAG_INFO("ShotgunTrace enabled: first six player shells; first 32 Haze-ammo AddObject calls. Test build only; angles/damage/recovery policy unchanged.");
#endif
}
}
