#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "StoryPolicy.h"
#include "GiftCatalog.h"
#include "WeaponRegistry.h"
#include <cmath>
#include <cstddef>
#include <chrono>
#include <random>
namespace hazeStory {
inline State state;
inline std::recursive_mutex mutex;
inline constexpr unsigned record=0x48415354;
inline bool running=false,loaded=false,registered=false,queued=false;
inline unsigned gunRecords=0,gunRecordVersion=0;
inline bool modernCooldownRecord=false;
inline unsigned silverLevel=10;
inline std::uint64_t generation=0;
template<class T>T* form(unsigned id){const auto d=RE::TESDataHandler::GetSingleton();return d?d->LookupForm<T>(id,"Haze_Arsenal.esp"):nullptr;}
inline void observeRecord(unsigned type,unsigned version,unsigned size){
 std::scoped_lock guard(mutex);
 if(type==0x5546474D&&((version==1&&size==20)||(version==2&&size==24)||((version==3||version==4)&&size==28))){
  gunRecords=std::min(gunRecords+1,4096u);gunRecordVersion=std::max(gunRecordVersion,version);
 }
 if(type==0x48534750&&version>=2)modernCooldownRecord=true;
}
inline EngineProgress engineProgress(){
 EngineProgress e;
 const auto flag=[](unsigned local){const auto g=form<RE::TESGlobal>(local);return g&&std::isfinite(g->value)&&g->value>=1;};
 e.introDone=flag(0x2301);e.spawned=flag(0x2300);e.silver=flag(0x2302);
 if(const auto q=form<RE::TESQuest>(0x2303)){e.completed=q->IsCompleted();e.stage=q->GetCurrentStageID();}
 return e;
}
inline void globals(){for(auto [id,value]:{std::pair{0x2300,state.spawn},std::pair{0x2301,state.intro},std::pair{0x2302,state.silver}})if(auto g=form<RE::TESGlobal>(id))g->value=static_cast<float>(value);}
// Haze's combat values live in her NPC_ record now (Haze_Arsenal.esp 002200 AIDT = the vanilla hireling Jenassa's:
// Aggressive, Foolhardy, Helps Friends), at her shop and as a follower. Protect (Papyrus) no longer writes Aggression /
// Assistance or stops her combat. Older saves kept Protect's Aggression 0 / Assistance 0 as base values: they are set back to
// the record's values once per load (no polling). Her combat start queues her for the NPC gun AI (event, not a poll).
inline bool following(){const auto a=form<RE::Actor>(0x2208);return a&&!a->IsDead()&&a->IsPlayerTeammate();}
inline constexpr float hazeAggression=1.f,hazeConfidence=4.f,hazeAssistance=1.f;   // = Haze_Arsenal.esp NPC_ 002200 AIDT
inline void combatValues(){
 const auto a=form<RE::Actor>(0x2208);if(!a)return;auto av=a->AsActorValueOwner();unsigned set=0;
 for(auto [v,want]:{std::pair{RE::ActorValue::kAggression,hazeAggression},std::pair{RE::ActorValue::kConfidence,hazeConfidence},std::pair{RE::ActorValue::kAssistance,hazeAssistance}})
  if(av->GetBaseActorValue(v)!=want){av->SetBaseActorValue(v,want);++set;}
 if(set)SKSE::log::info("Haze combat values restored to her record (older save): {} value(s)",set);
}
inline void call(const char* function){auto vm=RE::BSScript::Internal::VirtualMachine::GetSingleton();RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> cb;if(vm&&!vm->DispatchStaticCall("Haze_StoryBridge",function,RE::MakeFunctionArguments(),cb))SKSE::log::error("Haze story Papyrus dispatch failed: {}",function);}
inline void trace(RE::StaticFunctionTag*,std::string message){SKSE::log::info("Haze story bridge: {}",message);}
inline void prepareIntro(){
 auto q=form<RE::TESQuest>(0x2303);if(!q||q->IsCompleted()||state.migrated)return;
 // Completion is guarded by serialized StoryPolicy. Failed starts must remain retryable.
 q->data.flags.reset(RE::QuestFlag::kRunOnce);
 q->data.flags.set(RE::QuestFlag::kWarnOnAliasFillFailure);
 // Targets are assigned explicitly after startup; unavailable references must not veto startup.
 for(auto alias:q->aliases)if(alias&&alias->aliasID<=1){alias->flags.set(RE::BGSBaseAlias::FLAGS::kOptional);alias->flags.set(RE::BGSBaseAlias::FLAGS::kAllowDisabled);alias->flags.set(RE::BGSBaseAlias::FLAGS::kAllowReserved);}
}
inline void reportQuest(unsigned id,const char* label){
 auto q=form<RE::TESQuest>(id);auto c=RE::ConsoleLog::GetSingleton();
 if(!q){if(c)c->Print("Haze %s quest: MISSING",label);return;}
 bool enabled=q->IsEnabled(),starting=q->IsStarting(),stopped=q->IsStopped();
 if(c)c->Print("Haze %s: actualStage=%u enabled=%d starting=%d stopped=%d completed=%d active=%d",label,q->GetCurrentStageID(),enabled,starting,stopped,q->IsCompleted(),q->IsActive());
 HAZE_DIAG_INFO("Haze {} actualStage={} enabled={} starting={} stopped={} completed={} active={}",label,q->GetCurrentStageID(),enabled,starting,stopped,q->IsCompleted(),q->IsActive());
 for(auto obj:q->objectives)if(obj){if(c)c->Print("  objective=%u state=%u (0=hidden,1=shown,3=completed+shown)",obj->index,static_cast<unsigned>(obj->state.get()));}
 for(unsigned alias=0;alias<q->aliases.size();++alias){auto ref=q->GetAliasedRef(alias).get();HAZE_DIAG_INFO("Haze {} alias={} ref={:08X}",label,alias,ref?ref->GetFormID():0);}
}
inline bool inside(){auto p=RE::PlayerCharacter::GetSingleton();auto c=p?p->GetParentCell():nullptr;return c&&c->GetFormID()==0x133C6;}
inline void sync(){std::scoped_lock guard(mutex);
 if(!running)return;auto p=RE::PlayerCharacter::GetSingleton();if(!p)return;
 auto oldStage=state.stage,oldSilver=state.silver;
 // The optional skill patch changes only its own progression mode. Existing
 // completed introductions stay sticky; silver access follows the new skill.
 // A CSF outage suspends effects, not installed progression/story conditions.
 bool custom=hazeSkill::moduleInstalled();
 evaluate(state,p->GetLevel(),p->GetBaseActorValue(RE::ActorValue::kArchery),inside(),silverLevel,custom,custom?hazeSkill::level->value:0.f);
 // A future quest may set this public global; once unlocked it is sticky.
 if(auto g=form<RE::TESGlobal>(0x2302);!custom&&g&&g->value>=1)state.silver=1;
 globals();
 if(oldSilver!=state.silver)hazeMerchant::refresh("story unlock");
 if(auto a=form<RE::Actor>(0x2208)){if(state.stage>=20||state.intro){if(a->IsDisabled())a->Enable(false);}else if(!a->IsDisabled())a->Disable();}
 prepareIntro();
 // Start the intro on the main thread, independent of the dialogue's latent Start.
 if(state.stage>=10&&!state.migrated){if(auto q=form<RE::TESQuest>(0x2303);q&&!q->IsCompleted()&&!q->IsEnabled()&&!q->IsStarting()){bool accepted=q->Start();SKSE::log::info("Haze intro native Start accepted={} actualStage={}",accepted,q->GetCurrentStageID());}}
 // Completed introductions require no further Papyrus synchronization.
 if(state.stage>=10&&!state.migrated){auto q=form<RE::TESQuest>(0x2303);if(q&&!q->IsCompleted())call("Sync");}
 if(auto q=form<RE::TESQuest>(0x2304);q&&!q->IsEnabled()&&!q->IsStarting())call("StartDialogue");
 if(oldStage!=state.stage||oldSilver!=state.silver)SKSE::log::info("Haze story stage={} intro={} silver={} migrated={}",state.stage,state.intro,state.silver,state.migrated);
}
inline void schedule(){std::scoped_lock guard(mutex);if(!running||queued)return;queued=true;auto epoch=generation;SKSE::GetTaskInterface()->AddTask([epoch]{std::scoped_lock taskGuard(mutex);if(epoch!=generation)return;queued=false;sync();});}
inline int getStage(RE::StaticFunctionTag*){std::scoped_lock guard(mutex);return running?static_cast<int>(state.stage):-1;}
inline bool isMigration(RE::StaticFunctionTag*){std::scoped_lock guard(mutex);return state.migrated!=0;}
inline void finish(RE::StaticFunctionTag*){std::scoped_lock guard(mutex);auto epoch=generation;SKSE::GetTaskInterface()->AddTask([epoch]{std::scoped_lock taskGuard(mutex);if(epoch==generation&&running&&complete(state)){globals();call("Sync");SKSE::log::info("Haze first meeting complete");}});}
inline void giveGift(RE::StaticFunctionTag*){
 std::scoped_lock guard(mutex);if(!running||!giftEligible(state))return;
 const auto epoch=generation;
 SKSE::GetTaskInterface()->AddTask([epoch]{
  std::scoped_lock taskGuard(mutex);if(epoch!=generation||!running||!giftEligible(state))return;
  auto player=RE::PlayerCharacter::GetSingleton();if(!player)return;
  // All candidates must resolve before selecting: missing data must not bias
  // the random gift or leave the player with only one half of a set.
  auto tierOne=form<RE::BGSKeyword>(0xD01);
  if(!tierOne){SKSE::log::error("Haze intro gift blocked: Haze_Tier1 keyword missing");return;}
  bool catalogReady=true;
  auto gifts=giftCatalog([&](unsigned id){
   auto weapon=form<RE::TESObjectWEAP>(id);
   if(!weapon){catalogReady=false;return false;}
   return weapon->HasKeyword(tierOne);
  });
  if(!catalogReady){SKSE::log::error("Haze intro gift blocked: registered gun missing");return;}
  if(gifts.empty()){SKSE::log::error("Haze intro gift blocked: no sale-enabled Tier 1 guns");return;}
  std::vector<RE::TESObjectWEAP*> weapons(gifts.size());std::vector<RE::TESAmmo*> ammunition(gifts.size());
  for(unsigned i=0;i<gifts.size();++i)if(!(weapons[i]=form<RE::TESObjectWEAP>(gifts[i].weapon))||!(ammunition[i]=form<RE::TESAmmo>(gifts[i].ammo))){SKSE::log::error("Haze intro gift blocked: missing set {}",i);return;}
  // P2: SHOP gift pack guns (tier 1). A pack gun that does not resolve is left out, never blocks the gift.
  for(std::size_t k=0;k<hazeRegistry::extraCount;++k){
   const auto* g=hazePacks::gunOfSlot(hazeRegistry::originals+k);if(!g||!g->shop||!g->shop->gift||g->ammo>=giftRounds.size())continue;
   auto weapon=hazeRegistry::extraForms[k];auto ammo=form<RE::TESAmmo>(hazeAmmo::standard(g->ammo));
   if(!weapon||!ammo||!weapon->HasKeyword(tierOne))continue;
   gifts.push_back({weapon->GetLocalFormID(),hazeAmmo::standard(g->ammo),giftRounds[g->ammo]});weapons.push_back(weapon);ammunition.push_back(ammo);
  }
  for(unsigned i=0;i<gifts.size();++i){
   const auto cls=(gifts[i].ammo-0x2800)/2;
   auto keyword=form<RE::BGSKeyword>(hazeAmmo::keyword(cls));
   unsigned classes=0;
   for(unsigned c=0;c<hazeAmmo::count;++c)if(auto k=form<RE::BGSKeyword>(hazeAmmo::keyword(c));k&&weapons[i]->HasKeyword(k))++classes;
   if(classes!=1||!keyword||!weapons[i]->HasKeyword(keyword)||!ammunition[i]->HasKeyword(keyword)){
    SKSE::log::error("Haze intro gift blocked: class/ammo keyword mismatch set={}",i);return;
   }
  }
  // Non-security gameplay randomness: a clock seed avoids random_device failure
  // throwing through the game's task queue. uniform_int_distribution is unbiased.
  static std::mt19937 rng(static_cast<std::mt19937::result_type>(std::chrono::steady_clock::now().time_since_epoch().count()));
  const auto selected=std::uniform_int_distribution<unsigned>(0,static_cast<unsigned>(gifts.size()-1))(rng);
  const auto& set=gifts[selected];auto weapon=weapons[selected];auto ammo=ammunition[selected];
  auto before=player->GetInventoryCounts();const auto beforeWeapon=before[weapon],beforeAmmo=before[ammo];
  if(!inventoryRoom(beforeWeapon,beforeAmmo,set.rounds)||!reserveGift(state,true))return;
  // This main-thread transaction has no latent Papyrus wait, per-frame polling,
  // or save interleave. Reserve first to reject inventory-event re-entry.
  player->AddObjectToContainer(weapon,nullptr,1,nullptr);
  player->AddObjectToContainer(ammo,nullptr,set.rounds,nullptr);
  auto after=player->GetInventoryCounts();
  if(!giftCommitted(beforeWeapon,after[weapon],beforeAmmo,after[ammo],set.rounds)){
   const auto addedWeapon=std::clamp<std::int64_t>(static_cast<std::int64_t>(after[weapon])-beforeWeapon,0,1);
   const auto addedAmmo=std::clamp<std::int64_t>(static_cast<std::int64_t>(after[ammo])-beforeAmmo,0,set.rounds);
   if(addedWeapon)player->RemoveItem(weapon,static_cast<std::int32_t>(addedWeapon),RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);
   if(addedAmmo)player->RemoveItem(ammo,static_cast<std::int32_t>(addedAmmo),RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);
   state.giftClaimed=0;SKSE::log::error("Haze intro gift failed; partial inventory transfer rolled back");return;
  }
  SKSE::log::info("Haze intro gift delivered once: WEAP={:06X} AMMO={:06X} rounds={}",set.weapon,set.ammo,set.rounds);
 });
}
inline void unlock(RE::StaticFunctionTag*){std::scoped_lock guard(mutex);auto epoch=generation;SKSE::GetTaskInterface()->AddTask([epoch]{std::scoped_lock taskGuard(mutex);if(epoch==generation&&running){state.silver=1;globals();hazeMerchant::refresh("silver story event");}});}
struct Events:RE::BSTEventSink<RE::LevelIncrease::Event>,RE::BSTEventSink<RE::SkillIncrease::Event>,RE::BSTEventSink<RE::TESActorLocationChangeEvent>,RE::BSTEventSink<RE::TESCellFullyLoadedEvent>,RE::BSTEventSink<RE::MenuOpenCloseEvent>,RE::BSTEventSink<RE::TESCombatEvent>{
 RE::BSEventNotifyControl ProcessEvent(const RE::LevelIncrease::Event*,RE::BSTEventSource<RE::LevelIncrease::Event>*)override{schedule();return RE::BSEventNotifyControl::kContinue;}
 RE::BSEventNotifyControl ProcessEvent(const RE::SkillIncrease::Event* e,RE::BSTEventSource<RE::SkillIncrease::Event>*)override{if(e&&e->actorValue==RE::ActorValue::kArchery)schedule();return RE::BSEventNotifyControl::kContinue;}
 RE::BSEventNotifyControl ProcessEvent(const RE::TESActorLocationChangeEvent* e,RE::BSTEventSource<RE::TESActorLocationChangeEvent>*)override{if(e&&e->actor.get()==RE::PlayerCharacter::GetSingleton())schedule();return RE::BSEventNotifyControl::kContinue;}
 RE::BSEventNotifyControl ProcessEvent(const RE::TESCellFullyLoadedEvent*,RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*)override{schedule();return RE::BSEventNotifyControl::kContinue;}
 RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* e,RE::BSTEventSource<RE::MenuOpenCloseEvent>*)override{if(e&&!e->opening&&(e->menuName=="Console"||e->menuName=="StatsMenu"||e->menuName=="Loading Menu"||e->menuName=="Journal Menu"))schedule();if(e&&!e->opening&&e->menuName==RE::ContainerMenu::MENU_NAME)hazeNpc::queueTeammateRounds();return RE::BSEventNotifyControl::kContinue;}   // rounds put in Haze go back; every infinite companion
 RE::BSEventNotifyControl ProcessEvent(const RE::TESCombatEvent* e,RE::BSTEventSource<RE::TESCombatEvent>*)override{if(running&&e&&e->actor.get()==form<RE::Actor>(0x2208)&&e->newState!=RE::ACTOR_COMBAT_STATE::kNone){if(auto h=form<RE::Actor>(0x2208))hazeNpc::post(h->GetFormID());}return RE::BSEventNotifyControl::kContinue;}   // gun AI registers her
};
inline Events events;
// called by the plugin after its main lock is released (startup sinks).
inline void registerSinks(){
 if(registered)return;registered=true;
 RE::LevelIncrease::GetEventSource()->AddEventSink(&events);RE::SkillIncrease::GetEventSource()->AddEventSink(&events);
 auto e=RE::ScriptEventSourceHolder::GetSingleton();e->AddEventSink<RE::TESActorLocationChangeEvent>(&events);e->AddEventSink<RE::TESCellFullyLoadedEvent>(&events);e->AddEventSink<RE::TESCombatEvent>(&events);RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(&events);
}
inline void init(){
 std::ifstream in("Data/SKSE/Plugins/HazeStory.ini");std::string line;while(std::getline(in,line)){if(line.rfind("SilverUnlockLevel=",0)==0){try{silverLevel=std::clamp(std::stoi(line.substr(18)),0,1000);}catch(...){}}}
}
inline void begin(bool newGame){std::scoped_lock guard(mutex);
 if(newGame){state={};loaded=false;gunRecords=gunRecordVersion=0;modernCooldownRecord=false;}
 // Read engine progress BEFORE globals() writes the restored native state.
 // Never fabricate stage100 from the existence of unrelated gun records.
 const auto evidence=newGame?EngineProgress{}:engineProgress();
 const auto restored=recover(state,loaded,evidence);state=restored.story;
 SKSE::log::info("Haze story recovery: stored={} gunRecords={} gunVersion={} modernCooldown={} engineStage={} engineCompleted={} introGlobal={} spawnGlobal={} decision={} nativeStage={} migration={} gift={}",
  loaded,gunRecords,gunRecordVersion,modernCooldownRecord,evidence.stage,evidence.completed,evidence.introDone,evidence.spawned,
  static_cast<unsigned>(restored.reason),state.stage,state.migrated,state.giftClaimed);
 running=true;globals();combatValues();call("Protect");schedule();   // record values once per load; Protect = friendly rank only
}
inline void reset(){std::scoped_lock guard(mutex);running=loaded=queued=false;state={};gunRecords=gunRecordVersion=0;modernCooldownRecord=false;++generation;}
inline void save(SKSE::SerializationInterface* s){
 std::scoped_lock guard(mutex);const SavedStateV3 saved{state,1};
 if((valid(state)||empty(state))&&(!s->OpenRecord(record,3)||!s->WriteRecordData(&saved,sizeof(saved))))SKSE::log::error("Haze story presence save failed");
}
inline void load(SKSE::SerializationInterface* s,unsigned ver,unsigned len){
 std::scoped_lock guard(mutex);std::array<std::byte,sizeof(SavedStateV3)> bytes{};
 if(len>bytes.size()||s->ReadRecordData(bytes.data(),len)!=len)return;
 if(const auto decoded=decode(ver,bytes.data(),len)){state=*decoded;loaded=true;}
 else SKSE::log::warn("Haze story record rejected: version={} size={}; engine progress will be checked",ver,len);
}
inline bool command(int mode){std::scoped_lock guard(mutex);if(!running)return false;auto c=RE::ConsoleLog::GetSingleton();if(mode==11){if(c)c->Print("Haze Story: stage=%u spawn=%u intro=%u silver=%u migration=%u gift=%u. Character level >= 2.",state.stage,state.spawn,state.intro,state.silver,state.migrated,state.giftClaimed);reportQuest(0x2303,"Intro");reportQuest(0x2304,"Dialogue");return true;}if(mode==12){unlock(nullptr);if(c)c->Print("Haze silver unlocked permanently for this save.");return true;}return false;}
}
