#pragma once
#include "IniCache.h"
#include "DiagLog.h"
#include "../../shared/HazeText.h"
#include "LocationalResolution.h"
#include "LocationalExpansion.h"
#include "HitConditions.h"
#include "WeaponRegistry.h"
#include "CIF/ModAPI.h"
#include "CombatNotices.h"
#include "Variants.h"
#include <atomic>
#include <fstream>
#include <chrono>
#include "LocationalDebug.h"

// Optional CIF V2 synchronous PreHit + region query. No CIF HitMapping,
// ProcessHit replay, asynchronous HitData/NiNode cache or direct health write.
namespace hazeLocation {
inline std::atomic<CIF_API::Interface_V2*> api=nullptr;
inline std::atomic_bool preference=true,diagnostics=false,conflict=false,sessionReady=false,mappingsReady=false;
inline std::atomic<State> state=State::waiting;
inline RE::BGSKeyword *helmetKeyword=nullptr,*heavyKeyword=nullptr,*lightKeyword=nullptr;
inline std::array<RE::BGSKeyword*,3> neckExclusions{};
inline RE::BGSKeyword* npcKeyword=nullptr; // CIF Haze_HumanoidFallback filter
inline std::unordered_map<RE::TESObjectWEAP*,unsigned> weaponClasses;
inline std::atomic_uint64_t queries=0,applied=0,unknown=0,offThread=0,reentered=0,invalid=0,apiFailures=0;
inline std::atomic_uint64_t timedQueries=0,totalNs=0,maxNs=0;
inline std::array<std::atomic_uint64_t,6> regions{};
inline std::atomic_uint detailBudget=0;
inline void (*onCifHit)(RE::HitData&)=nullptr;
inline bool callbackRegistered=false;
inline thread_local bool cifHitContext=false;
inline std::recursive_mutex queryMutex; // CIF callbacks may run concurrently.
inline std::array<std::atomic_uint64_t,12> classQueries{},classMapped{},classUnknown{};
inline std::atomic_uint64_t equipmentRevision=1;
struct GearCache {RE::ActorHandle actor;std::uint64_t revision=0;Helmet helmet=Helmet::none;};
inline std::array<GearCache,256> gearCache;
class EquipmentSink final:public RE::BSTEventSink<RE::TESEquipEvent> {
 RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent*,RE::BSTEventSource<RE::TESEquipEvent>*)override{
  // Event may come from a foreign thread: invalidate using one atomic only.
  equipmentRevision.fetch_add(1,std::memory_order_relaxed);return RE::BSEventNotifyControl::kContinue;
 }
};
inline EquipmentSink equipmentSink;
// C07 identified PlayerCharacter update, but actual feedback shows that this
// is not the queued hit-application/SKSE game-task executor in this runtime.
// Keep both IDs for diagnosis. Initialization requires the task executor;
// live hit queries are authorized by the official CIF PreHit callback instead.
inline std::atomic_uint32_t gameThread=0;
// Actor updates can run on a different engine thread from queued hit application.
// Record the SKSE game-task executor separately; never learn it from an arbitrary hit.
inline std::atomic_uint32_t taskThread=0,lastRejectedThread=0;
inline std::atomic_bool initPending=false;
inline std::atomic_uint threadChanges=0;
inline bool mainThread(){return sameThread(taskThread.load(std::memory_order_acquire),GetCurrentThreadId());}
inline void observeTaskThread(){
 const auto id=GetCurrentThreadId();const auto previous=taskThread.exchange(id,std::memory_order_release);
 if(previous!=id)SKSE::log::info("Haze location SKSE game-task thread={} previous={} playerUpdate={}",id,previous,gameThread.load());
}
inline void observeGameThread(){ // Player update hook only.
 const std::uint32_t id=GetCurrentThreadId();
 const auto old=gameThread.exchange(id,std::memory_order_relaxed);
 if(old!=id&&threadChanges.fetch_add(1,std::memory_order_relaxed)<4){
  auto m=RE::Main::GetSingleton();
  SKSE::log::info("Haze location game thread observed id={} previous={} Main::threadID={}",id,old,m?static_cast<std::uint32_t>(m->threadID):0u);
 }
}
inline void publish(){state.store(effective(preference.load(),conflict.load(),api.load()!=nullptr,sessionReady.load(),mappingsReady.load(),initPending.load()),std::memory_order_release);}
inline bool loaded(const char* name){auto d=RE::TESDataHandler::GetSingleton();auto p=d?d->LookupModByName(name):nullptr;return p&&p->compileIndex!=0xFF;}
inline void settings(){
 Settings s;auto defaults=hazeIni::open("Data/MCM/Config/Haze_Arsenal/settings.ini");auto saved=hazeIni::open("Data/MCM/Settings/Haze_Arsenal.ini");
 readSettings(defaults,s);readSettings(saved,s);
 preference=s.enabled;if(diagnostics.exchange(s.diagnostics)!=s.diagnostics)detailBudget=0;
 debug::setEnabled(s.hitMessages);
 if(!s.enabled)debug::invalidate();
 publish();
}
inline std::string status(){
 switch(state.load(std::memory_order_acquire)){
 case State::off:return HZT("사용자 설정 OFF");
 case State::conflict:return HZT("작동 안 함 — 기존 ALD를 해제하세요");
 case State::unavailable:return HZT("작동 안 함 — CIF V2 API 연결 실패");
 case State::waiting:return HZT("게임 로드 후 준비");
 case State::mappingMissing:return HZT("작동 안 함 — CIF 부위 매핑/필수 키워드 확인 필요");
 case State::active:return offThread.load()>0&&applied.load()==0?HZT("CIF 연결됨 — 명중 처리 차단 (진단 확인)"):HZT("ON — CIF 연결됨 / Haze 부위 피해");
 }
 return HZT("준비되지 않음");
}
inline void report(){
 for(unsigned i=0;i<12;++i)SKSE::log::info("Haze location class={} silver={} queries={} mapped={} unknown={}",i/2,bool(i%2),classQueries[i].load(),classMapped[i].load(),classUnknown[i].load());
 SKSE::log::info("Haze location threads: playerUpdate={} gameTask={} lastRejected={}",gameThread.load(),taskThread.load(),lastRejectedThread.load());
 SKSE::log::info("Haze location: status={} preference={} queries={} applied={} unknown={} offThread={} reentered={} invalid={} apiFailures={} region[unknown/head/neck/arms/legs/torso]={}/{}/{}/{}/{}/{} timed={} avgUs={:.3f} maxUs={:.3f} baseline={}",
  static_cast<int>(state.load()),preference.load(),queries.load(),applied.load(),unknown.load(),offThread.load(),reentered.load(),invalid.load(),apiFailures.load(),
  regions[0].load(),regions[1].load(),regions[2].load(),regions[3].load(),regions[4].load(),regions[5].load(),
  timedQueries.load(),timedQueries.load()?double(totalNs.load())/timedQueries.load()/1000.:0.,double(maxNs.load())/1000.,baselineSHA);
}
// called by the plugin after its main lock is released (startup sinks).
inline void registerSinks(){if(auto events=RE::ScriptEventSourceHolder::GetSingleton())events->AddEventSink<RE::TESEquipEvent>(&equipmentSink);}
inline void init(){
 auto d=RE::TESDataHandler::GetSingleton();if(!d)return;
 std::array<unsigned,6> registered{};unsigned missing=0;
 for(const auto& v:variants)if(!hazeRegistry::retired(v.id)&&!hazeRegistry::removed(v.id)){   // gun table status
  if(auto weapon=d->LookupForm<RE::TESObjectWEAP>(v.id,v.owner)){weaponClasses.emplace(weapon,v.cal);++registered[v.cal];}
  else{++missing;SKSE::log::warn("Haze location weapon missing {} {:06X}",v.owner,v.id);}
 }
 // Registered extras: same caliber class as their profile, so CIF location damage applies.
 for(std::size_t k=0;k<hazeRegistry::extraCount;++k){const auto c=hazePacks::classOf(hazeRegistry::originals+k,variants[hazeRegistry::extraProfiles[k]].cal);weaponClasses.emplace(hazeRegistry::extraForms[k],c);++registered[c];}   // pack perkClass
 SKSE::log::info("Haze location weapon coverage total={} missing={} class[AR/SMG/pistol/DMR/sniper/shotgun]={}/{}/{}/{}/{}/{}",weaponClasses.size(),missing,registered[0],registered[1],registered[2],registered[3],registered[4],registered[5]);
 // Immutable form pointers have game-data lifetime. No hit-time form lookup.
 for(auto keyword:d->GetFormArray<RE::BGSKeyword>())if(keyword){
  auto name=keyword->GetFormEditorID();if(!name)continue;
  const std::string_view id=name;
  if(id=="ArmorHelmet")helmetKeyword=keyword;
  else if(id=="ArmorHeavy")heavyKeyword=keyword;
  else if(id=="ArmorLight")lightKeyword=keyword;
  else if(id=="ActorTypeDragon")neckExclusions[0]=keyword;
  else if(id=="ActorTypeDwarven")neckExclusions[1]=keyword;
  else if(id=="ActorTypeUndead")neckExclusions[2]=keyword;
  else if(id=="ActorTypeNPC")npcKeyword=keyword;
 }
 // Compatibility is not supported. This gate is only a double-damage guard.
 conflict=loaded("Haze_Arsenal_ALD.esp")||GetModuleHandleW(L"ArcheryLocationalDamage.dll")!=nullptr;
 settings();
}
inline void suspend(){sessionReady=false;mappingsReady=false;initPending=false;equipmentRevision.fetch_add(1);debug::invalidate();publish();}
// Startup runs in the SKSE game-task queue, whose thread is recorded by caller.
inline void begin(){
 suspend();
 if(!mainThread()){
  initPending=true;publish();
  SKSE::log::warn("Haze location init refused: not the observed game-task thread (current={} expected={})",GetCurrentThreadId(),taskThread.load());
  return;
 }
 if(conflict){publish();SKSE::log::warn("Haze location inactive: remove ALD DLL and Haze ALD patch for the CIF replacement test");return;}
 auto handle=GetModuleHandleW(L"CoreImpactFramework.dll");
 if(handle){
  auto request=reinterpret_cast<CIF_API::_RequestPluginAPI>(GetProcAddress(handle,"RequestPluginAPI"));
  if(request)api=static_cast<CIF_API::Interface_V2*>(request(CIF_API::InterfaceVersion::V2,"UFGNative",REL::Version{0,25,20,0}));
 }
 if(auto cif=api.load()){
  if(!callbackRegistered){
   cif->RegisterPreHitCallback("HazeArsenalLocation",-100,[](const std::string,RE::HitData& hit){
    if(!onCifHit||state.load()!=State::active)return;
    struct Scope{bool previous=cifHitContext;Scope(){cifHitContext=true;}~Scope(){cifHitContext=previous;}} scope;
    onCifHit(hit);
   });
   callbackRegistered=true;
   SKSE::log::info("Haze location: official CIF synchronous PreHit callback registered; no thread-ID whitelist for hits");
  }
  auto p=RE::PlayerCharacter::GetSingleton();
  // Called after new/load game on the game thread; the official API's supported
  // startup phase. This probes mappings once, never per frame.
  const bool keywords=helmetKeyword&&heavyKeyword&&lightKeyword&&std::all_of(neckExclusions.begin(),neckExclusions.end(),[](auto k){return k!=nullptr;});
  mappingsReady=p&&keywords&&!cif->GetBipedBonesMap(p,false).empty();
  sessionReady=true;
  SKSE::log::info("Haze location API V2 connected CIF={} mappingReady={}; base damage remains native Haze",cif->GetVersion().string(),mappingsReady.load());
 }else ++apiFailures;
 publish();report();
}
inline Helmet helmet(RE::Actor* target){
 // Use actual worn items, including invisible/hidden helmets. GetInventory()
 // copies the full inventory; VisitWornItems avoids that allocation. Cache only
 // the scalar result plus a weak actor handle, invalidated on equip/load events.
 const auto handle=target->GetHandle();const auto revision=equipmentRevision.load();
 auto& cached=gearCache[target->GetFormID()%gearCache.size()];
 if(cached.revision==revision&&cached.actor==handle)return cached.helmet;
 struct Visitor final:RE::InventoryChanges::IItemChangeVisitor {
  Helmet value=Helmet::none;
  RE::BSContainer::ForEachResult Visit(RE::InventoryEntryData* item)override{
   auto armor=item&&item->object?item->object->As<RE::TESObjectARMO>():nullptr;
   if(armor&&armor->HasKeyword(helmetKeyword)){
    if(armor->HasKeyword(heavyKeyword)){value=Helmet::heavy;return RE::BSContainer::ForEachResult::kStop;}
    if(armor->HasKeyword(lightKeyword))value=Helmet::light;
   }
   return RE::BSContainer::ForEachResult::kContinue;
  }
 } visitor;
 if(auto changes=target->GetInventoryChanges(true))changes->VisitWornItems(visitor);
 cached={handle,revision,visitor.value};return visitor.value;
}
inline bool excludedNeck(RE::Actor* target){
 for(auto k:neckExclusions)if(k&&target->HasKeyword(k))return true;
 return false;
}
// ----: additional locations and worn-state foundation ----------
// CIF selects its mapping by the race skeleton path (lower-case) for the actor's
// sex; Haze resolves the same path to the CIF profile that owns the registered
// node rows. Race forms have game-data lifetime; the cache stores only scalars.
struct ProfileCache{const RE::TESRace* race=nullptr;std::uint8_t sex=0;std::int16_t profile=-1;};
inline std::array<ProfileCache,32> profileCache{};
inline int profileOf(RE::Actor* target){ // caller holds queryMutex
 auto race=target->GetRace();auto base=target->GetActorBase();
 const std::uint8_t sex=base&&base->GetSex()==RE::SEX::kFemale?1:0;
 int profile=-1;
 if(race){
  auto& cached=profileCache[(race->GetFormID()*2u+sex)%profileCache.size()];
  if(cached.race==race&&cached.sex==sex)profile=cached.profile;
  else{
   std::string path=race->skeletonModels[sex].model.c_str()?race->skeletonModels[sex].model.c_str():"";
   for(auto& c:path){if(c=='/')c='\\';else if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');}
   profile=expansion::profileForSkeleton(path);
   cached={race,sex,static_cast<std::int16_t>(profile)};
  }
 }
 // Keyword-filtered Haze fallback only when no skeleton mapping owns this actor.
 if(profile<0&&expansion::npcFallbackProfile>=0&&npcKeyword&&target->HasKeyword(npcKeyword))profile=expansion::npcFallbackProfile;
 return profile;
}
// CIF Extra: re-read the SELECTED node's ancestry within the held 3D and the
// actual equipped forms. Every node with that name is inspected (bounded); an
// incomplete scan or a missing node keeps the hit unclassified (G-11 F1/F2).
inline expansion::Location equipmentOf(RE::Actor* target,RE::NiAVObject* root,std::string_view node){
 const auto scan=expansion::scanEquipment(root,node,
  [](RE::NiAVObject* o){const char* n=o->name.c_str();return std::string_view{n?n:""};},
  [](RE::NiAVObject* o)->RE::NiAVObject*{return o->parent;},
  [](RE::NiAVObject* o,auto&& push){if(auto n=o->AsNode())for(auto& child:n->GetChildren())push(child.get());});
 if(!scan.complete||!scan.found||!scan.evidence)return expansion::Location::none; // no equip lookups needed
 auto left=target->GetEquippedObject(true),right=target->GetEquippedObject(false);
 auto armor=left?left->As<RE::TESObjectARMO>():nullptr;
 const bool shield=armor&&armor->IsShield();
 const bool weapon=(left&&left->As<RE::TESObjectWEAP>())||(right&&right->As<RE::TESObjectWEAP>());
 return expansion::decideEquipment(scan,shield,weapon);
}
// Production worn state for future conditions. Independent of debug ON/OFF,
// samples and messages (separate cache; the debug cache is unchanged).
struct WearCache{RE::ActorHandle actor;std::uint64_t revision=0;std::array<std::uint8_t,32> slots{};bool known=false;};
inline std::array<WearCache,64> wearCache;
inline hazeHit::Wear wornState(RE::Actor* target,std::uint32_t mask){
 if(!target||!mask)return {};
 std::scoped_lock guard(queryMutex);
 const auto handle=target->GetHandle();const auto revision=equipmentRevision.load();
 auto& cached=wearCache[target->GetFormID()%wearCache.size()];
 if(!cached.known||cached.revision!=revision||cached.actor!=handle){
  struct Visitor final:RE::InventoryChanges::IItemChangeVisitor {
   RE::TESObjectARMO* skin=nullptr;std::array<std::uint8_t,32> slots{};
   explicit Visitor(RE::TESObjectARMO* s):skin(s){}
   RE::BSContainer::ForEachResult Visit(RE::InventoryEntryData* item)override{
    auto armor=item&&item->object?item->object->As<RE::TESObjectARMO>():nullptr;
    if(armor&&armor!=skin){ // creature skin/natural armor is not a worn item
     const auto type=armor->GetArmorType();
     const std::uint8_t bit=type==RE::BIPED_MODEL::ArmorType::kHeavyArmor?hazeHit::wornHeavy:type==RE::BIPED_MODEL::ArmorType::kLightArmor?hazeHit::wornLight:hazeHit::wornCloth;
     const auto worn=static_cast<std::uint32_t>(armor->GetSlotMask().get());
     for(unsigned i=0;i<32;++i)if(worn>>i&1u)slots[i]|=bit;
    }
    return RE::BSContainer::ForEachResult::kContinue;
   }
  } visitor{target->GetSkin()};
  auto changes=target->GetInventoryChanges(true); // noInit: never initialise an inventory to read it
  if(changes)changes->VisitWornItems(visitor);
  cached={handle,revision,visitor.slots,changes!=nullptr};
 }
 return hazeHit::wear(cached.known,mask,cached.slots);
}
struct DebugGearCache{RE::ActorHandle actor;std::uint64_t revision=0;std::array<debug::Armor,32> slots{};bool known=false;};
inline std::array<DebugGearCache,64> debugGear;
inline debug::Armor debugArmor(RE::Actor* target,std::uint32_t mask){
 if(!mask)return debug::Armor::unknown;
 auto handle=target->GetHandle();auto revision=equipmentRevision.load();auto& cached=debugGear[target->GetFormID()%debugGear.size()];
 if(!cached.known||cached.revision!=revision||cached.actor!=handle){
  struct Visitor final:RE::InventoryChanges::IItemChangeVisitor {
   RE::TESObjectARMO* skin=nullptr;std::array<debug::Armor,32> slots{};
   explicit Visitor(RE::TESObjectARMO* s):skin(s){slots.fill(debug::Armor::none);}
   RE::BSContainer::ForEachResult Visit(RE::InventoryEntryData* item)override{
    auto armor=item&&item->object?item->object->As<RE::TESObjectARMO>():nullptr;
    if(armor&&armor!=skin){
     const auto type=armor->GetArmorType();auto kind=type==RE::BIPED_MODEL::ArmorType::kHeavyArmor?debug::Armor::heavy:type==RE::BIPED_MODEL::ArmorType::kLightArmor?debug::Armor::light:debug::Armor::clothing;
     auto wornMask=static_cast<std::uint32_t>(armor->GetSlotMask().get());
     for(unsigned i=0;i<32;++i)if(wornMask&(std::uint32_t{1}<<i))slots[i]=debug::merge(slots[i],kind);
    }
    return RE::BSContainer::ForEachResult::kContinue;
   }
  } visitor{target->GetSkin()};
  auto changes=target->GetInventoryChanges(true); // noInit: do not initialize inventory for a debug message.
  if(changes)changes->VisitWornItems(visitor);
  cached={handle,revision,visitor.slots,changes!=nullptr};
 }
 return cached.known?debug::covered(mask,cached.slots):debug::Armor::unknown;
}
struct Result {bool applied=false,head=false;Region region=Region::unknown;float factor=1.f;bool debugSample=false;debug::Armor armor=debug::Armor::unknown;
 DetailRegion detail=DetailRegion::none;expansion::Location extra=expansion::Location::none;std::uint32_t slots=0;};
// (v14 B02): CIF returned no part at all (empty node) - a hit close to the
// head node (12 units x scale, not more than 4 below it) counts as the head. Only that case; a CIF answer is never overridden.
inline bool headByBone(RE::NiAVObject* geometry,const RE::NiPoint3& pos){
 auto head=geometry?geometry->GetObjectByName("NPC Head [Head]"):nullptr;if(!head)return false;
 const auto& w=head->world;const float s=w.scale>0?w.scale:1.f;
 return pos.GetDistance(w.translate)<=12.f*s&&pos.z>=w.translate.z-4.f*s;
}
inline std::atomic_uint32_t headFallbacks=0,cifAnswerLogs=0;
// instanceClass = the caller checked that the player's held instance of hit.weapon has this class (a class-changed
// instance, e.g. a pistol set to smg, fires its class's ammunition while the form keeps its own class).
inline Result apply(RE::Actor* target,RE::HitData& hit,RE::Projectile* projectile,unsigned cls,bool silver,bool cqc,bool first,bool instanceClass=false){
 Result out;
 if(state.load(std::memory_order_acquire)!=State::active)return out;
 if(!first){++reentered;return out;}
 // Only the official CIF PreHit callback may query CIF here. CIF itself reads
 // the same live skeleton in this synchronous engine hit phase; engine jobs
 // need not share a Windows thread ID. No arbitrary caller or delayed HitData.
 // Our queryMutex protects Haze caches; CIF uses a shared callback lock.
 if(!cifHitContext){
  const auto id=GetCurrentThreadId();lastRejectedThread=id;
  if(offThread.fetch_add(1)<4)SKSE::log::warn("Haze location hit rejected thread={} gameTask={} playerUpdate={}",id,taskThread.load(),gameThread.load());
  return out;
 }
 std::scoped_lock queryGuard(queryMutex);
 auto cif=api.load();
 static std::atomic_uint32_t earlyLogs=0;   // test builds - why a player hit was not queried
 auto early=[&](const char* why){if(hazeDiagOn())if(earlyLogs.fetch_add(1)<16)SKSE::log::info("Haze location hit skipped: {} (class={})",why,cls);};
 if(!cif||!target||!projectile||cls>=6||hit.aggressor.get().get()!=RE::PlayerCharacter::GetSingleton()){if(hit.aggressor.get().get()==RE::PlayerCharacter::GetSingleton())early(!cif?"no CIF API":!projectile?"no projectile":"target / class");return out;}
 auto weapon=weaponClasses.find(hit.weapon);
 if(weapon==weaponClasses.end()||(weapon->second!=cls&&!instanceClass)){early("weapon class not mapped");return out;}
 auto victim=hit.target.get();
 const auto pos=hit.hitPosition;
 if(victim.get()!=target||!std::isfinite(pos.x)||!std::isfinite(pos.y)||!std::isfinite(pos.z)||
    !std::isfinite(hit.totalDamage)||hit.totalDamage<=0||target->IsDead()){++invalid;return out;}
 // Hold current 3D for the synchronous query only. No NiNode pointers escape.
 RE::NiPointer<RE::NiAVObject> geometry{target->Get3D1(false)};
 if(!geometry){++unknown;return out;}
 const bool timed=diagnostics.load(std::memory_order_relaxed);
 const auto started=timed?std::chrono::steady_clock::now():std::chrono::steady_clock::time_point{};
 ++queries;++classQueries[cls*2+(silver?1:0)];
 auto entry=cif->GetBipedEntry(target,pos);
 if(timed){
  auto elapsed=std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-started).count();
  const auto ns=static_cast<std::uint64_t>(std::max<std::int64_t>(0,elapsed));++timedQueries;totalNs.fetch_add(ns);
  auto old=maxNs.load();while(ns>old&&!maxNs.compare_exchange_weak(old,ns)){}
 }
 // CIF selects the skeleton/node. Haze interprets the existing result once;
 // debug remains on the original coarse Region, with no second CIF query.
 auto resolved=resolve(entry.bipedNode,entry.bipedLimb,entry.bipedKeys);
 if(resolved.region==Region::unknown&&entry.bipedNode.empty()&&headByBone(geometry.get(),pos)){
  resolved=ResolvedRegion{Region::head,DetailRegion::none};
  if(headFallbacks.fetch_add(1)<16)HAZE_DIAG_INFO("Haze location: CIF gave no part (CIF={}) - head by the head bone distance victim={:08X}",cif->GetVersion().string(),target->GetFormID());
 }
 // Additional locations reuse this one CIF result: equipment only for an
 // Extra-only answer, otherwise an exact registered (profile,node,limb) row.
 const auto extra=expansion::extraOnly(entry.bipedLimb,entry.bipedKeys)?equipmentOf(target,geometry.get(),entry.bipedNode):
  expansion::classifyNode(profileOf(target),entry.bipedNode,entry.bipedLimb);
 const auto location=expansion::effectiveLocation(resolved,extra);
 out.region=location.region;out.detail=location.detail;out.extra=extra;out.slots=hazeHit::slotMask(entry.bipedSlots);
 ++regions[static_cast<unsigned>(out.region)];
 if(out.region==Region::unknown){++unknown;++classUnknown[cls*2+(silver?1:0)];}
 else ++classMapped[cls*2+(silver?1:0)];
 out.head=out.region==Region::head;
 if(hazeDiagOn())if(cifAnswerLogs.fetch_add(1)<24){   // what CIF answered (test builds)
  std::string keys;for(const auto& k:entry.bipedKeys){if(!keys.empty())keys+=',';keys+=k;}
  HAZE_DIAG_INFO("Haze location CIF answer CIF={} victim={:08X} node='{}' limb='{}' keys=[{}] slots={} region={} damage={:.2f}",cif->GetVersion().string(),
   target->GetFormID(),entry.bipedNode,entry.bipedLimb,keys,entry.bipedSlots.size(),regionName(out.region),hit.totalDamage);
 }
 out.factor=expansion::multiplier(cls,silver,resolved,extra,out.head?helmet(target):Helmet::none,out.region==Region::neck&&excludedNeck(target),cqc);
 const float before=hit.totalDamage;
 out.applied=scale(hit.totalDamage,out.factor);
 if(out.applied)++applied;else ++invalid;
 // OFF: no extra armor visit, allocation, formatting or message. Shotgun armor
 // damage still follows the existing head/helmet path, independently of debug.
 if(out.applied&&hit.totalDamage>0&&cls!=5&&debug::reserveSample()){
  out.debugSample=true;out.armor=debugArmor(target,debug::slotMask(entry.bipedSlots));
 }
 if(timed&&detailBudget.fetch_add(1)<24){
  HAZE_DIAG_INFO("Haze location hit projectile={:08X} victim={:08X} class={} silver={} node={} region={} factor={:.4f} before={:.4f} after={:.4f}",projectile->GetFormID(),target->GetFormID(),cls,silver,entry.bipedNode,regionName(out.region),out.factor,before,hit.totalDamage);
  if(entry.bipedNode.empty()){
   auto race=target->GetRace();auto base=target->GetActorBase();
   const auto sex=base&&base->GetSex()==RE::SEX::kFemale?RE::SEX::kFemale:RE::SEX::kMale;
   const char* skeleton=race?race->skeletonModels[sex].model.c_str():"";
   HAZE_DIAG_INFO("Haze location empty entry victim={:08X} mappedGroups={} skeleton={} headNode={} spineNode={}",target->GetFormID(),cif->GetBipedBonesMap(target,true).size(),skeleton?skeleton:"",geometry->GetObjectByName("NPC Head [Head]")!=nullptr,geometry->GetObjectByName("NPC Spine2 [Spn2]")!=nullptr);
  }
 }
 return out;
}
}
