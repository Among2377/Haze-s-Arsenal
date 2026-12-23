#pragma once
#include "GunTraits.h"
#include "MerchantSupplyPolicy.h"
#include "MerchantRefreshPolicy.h"
#include "MerchantPartsPolicy.h"
#include "UpgradeKitPolicy.h"
#include "ModRuntime.h"
#include "DiagLog.h"
#include <format>
#include <mutex>
#include <random>
#include <string>
#include <chrono>
#include <functional>
#include <atomic>
#include <limits>
#include <unordered_set>
#include <string_view>
namespace hazeMerchant {
inline constexpr char plugin[]="Haze_Arsenal.esp";
inline constexpr std::uint32_t record=0x48415A56;
inline std::recursive_mutex mutex;
inline State state;
inline SupplyReceipts supply;
inline RefreshGate refreshGate;
inline std::atomic_bool running=false;
inline std::function<std::uint64_t()> startupBoundary;
inline std::function<void(std::uint64_t)> onMainMenu;
inline unsigned diagnosticLines=0;
inline bool keywordCheckReported=false;
inline std::unordered_set<std::uint32_t> missingReported;
inline double realNow(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
inline bool diagnostic(){if(diagnosticLines<64){++diagnosticLines;return true;}return false;}
inline void missing(const char* kind,unsigned local){
 if(missingReported.insert(local).second)SKSE::log::error("Haze vendor missing item: type={} local={:06X}; healthy items continue, missing supply stays pending",kind,local);
}
inline bool registered=false,ammoMigrated=false,retiredStockPurged=false,partsReady=false,vendorObserved=false;
// per extra registry slot, the cycle day whose SHOP pack copy is confirmed (session only); primed after the
// first refresh of a session (that refresh only records the cycle - a load never adds a second copy of the day).
inline std::vector<float> packOfferedDay; inline bool packSessionPrimed=false;
inline unsigned stockListLogs=0; inline std::array<unsigned,4> stockListOffered{};   // test-build vendor gun list log
inline std::unordered_map<RE::FormID,float> pendingActors;
inline std::mutex loadedInboxMutex;
inline LoadedReferenceBatch loadedInbox;
inline float actorPoll=0;inline std::atomic_uint64_t generation=0;
template<class T> T* form(unsigned local){
 static_assert(T::FORMTYPE!=RE::FormType::None,"LookupForm requires a concrete record type, not TESBoundObject/TESForm");
 const auto d=RE::TESDataHandler::GetSingleton();return d?d->LookupForm<T>(local,plugin):nullptr;
}
inline RE::Actor* merchant(){return form<RE::Actor>(0x2208);}
// the G1712 barter snapshot (05:10 KST, Hazetest) showed the
// actual Haze chest/faction/FLST, counts 1 and playable items, but every part/kit MISC
// had ownKeyword=false and keywordPass=false at runtime, although Haze_Arsenal.esp KWDA
// carries HazeModPart/HazeUpgradeKit and no active plugin overrides those records. The
// vendor list (include FLST 2204) matches keywords only, so the items never reached the
// sale list. Restore the authored keyword on the main thread at each session start and
// log what the item carried (keywords with owning plugin, record source files) so the
// mod that strips it can be identified. Inventory, prices, restock and filters unchanged.
inline void restoreItemKeywords(){
 const auto parts=form<RE::BGSKeyword>(0x34FF),kits=form<RE::BGSKeyword>(0x34FE);
 if(!parts||!kits){if(diagnostic())SKSE::log::error("Haze item keyword repair skipped: keyword form missing parts={} kits={}",parts!=nullptr,kits!=nullptr);return;}
 const auto file=[](const RE::TESForm* f){const auto source=f?f->GetFile(0):nullptr;return source?std::string(source->GetFilename()):std::string("-");};
 unsigned repaired=0,checked=0;
 const auto fix=[&](auto* item,RE::BGSKeyword* wanted){
  if(!item)return;++checked;
  if(item->HasKeyword(wanted))return;
  std::string carried;
  for(std::uint32_t i=0;i<item->numKeywords;++i){const auto k=item->keywords[i];carried+=std::format("{}{:08X}@{}",carried.empty()?"":",",k?k->GetFormID():0u,file(k));}
  std::string sources;
  if(item->sourceFiles.array)for(auto source:*item->sourceFiles.array)if(source)sources+=std::format("{}{}",sources.empty()?"":">",source->GetFilename());
  const bool added=item->AddKeyword(wanted);if(added)++repaired;
  if(diagnostic())SKSE::log::warn("Haze item keyword restored: item={:08X} keyword={:08X} added={} carried=[{}] sources=[{}]",item->GetFormID(),wanted->GetFormID(),added,carried,sources);
 };
 for(auto item:hazeModRuntime::allPartItems())fix(item,parts);
 for(const auto& kit:hazeUpgradeKits::catalog)fix(form<RE::TESObjectMISC>(kit.local),kits);
 // the Gun Guide BOOK (KWDA HazeUpgradeKit) is stripped the same way at
 // runtime (log: every part/kit MISC carried=[]), so it never passed the vendor list either.
 fix(form<RE::TESObjectBOOK>(0x3720),kits);
 if(repaired||!keywordCheckReported){SKSE::log::info("Haze item keyword check: items={} repaired={}",checked,repaired);keywordCheckReported=true;}
}
// One passive snapshot per loaded session, after Haze's barter menu opens.
// No inventory mutation, new polling, console command or saved-state change.
inline void observeBarterInventory(){
 if(vendorObserved)return;
 const auto target=RE::TESObjectREFR::LookupByHandle(RE::BarterMenu::GetTargetRefHandle());
 const auto actor=merchant();if(!target||target.get()!=actor)return;
 const auto expectedChest=form<RE::TESObjectREFR>(0x2209);
 const auto expectedFaction=form<RE::TESFaction>(0x2202);
 if(!expectedChest||!expectedFaction)return;
 // Read the faction already selected by the engine. The local CommonLib
 // GetVendorFaction() returns its old null value after lazy calculation.
 const auto faction=actor->GetActorRuntimeData().vendorFaction;
 const auto actualChest=faction?faction->vendorData.merchantContainer:nullptr;
 const auto list=faction?faction->vendorData.vendorSellBuyList:nullptr;
 const auto parts=form<RE::BGSKeyword>(0x34FF),kits=form<RE::BGSKeyword>(0x34FE);
 const auto expected=expectedChest->GetInventoryCounts(RE::TESObjectREFR::DEFAULT_INVENTORY_FILTER,true);
 const auto actual=actualChest&&actualChest!=expectedChest?
  actualChest->GetInventoryCounts(RE::TESObjectREFR::DEFAULT_INVENTORY_FILTER,true):expected;
 const auto fid=[](const RE::TESForm* f){return f?f->GetFormID():0;};
 HAZE_DIAG_INFO("Haze barter snapshot: target={:08X} faction={:08X} expectedFaction={:08X} chest={:08X} expectedChest={:08X} list={:08X} notBuySell={} partsKeywordInList={} kitKeywordInList={}",
  fid(actor),fid(faction),fid(expectedFaction),fid(actualChest),fid(expectedChest),fid(list),
  faction?faction->vendorData.vendorValues.notBuySell:false,list&&parts&&list->HasForm(parts),list&&kits&&list->HasForm(kits));
 const auto row=[&](RE::TESObjectMISC* item,bool kit){
  if(!item)return;
  const auto wanted=kit?kits:parts;
  const auto find=[&](const auto& inventory){const auto at=inventory.find(item);return at==inventory.end()?0:at->second;};
  const int expectedCount=find(expected),actualCount=actualChest?find(actual):0;
  if(!kit&&expectedCount<=0&&actualCount<=0)return;
  bool match=false;
  if(list){
   for(auto keyword:item->GetKeywords())if(keyword&&list->HasForm(keyword)){match=true;break;}
   const auto defaultKeyword=item->GetDefaultKeyword();
   if(defaultKeyword&&list->HasForm(defaultKeyword))match=true;
  }
  const bool keywordPass=list&&(faction->vendorData.vendorValues.notBuySell?!match:match);
  HAZE_DIAG_INFO("Haze barter item: form={:08X} kit={} expectedCount={} actualCount={} playable={} ownKeyword={} keywordPass={} flags={:08X}",
   fid(item),kit,expectedCount,actualCount,item->GetPlayable(),wanted&&item->HasKeyword(wanted),keywordPass,item->GetFormFlags());
 };
 const auto owned=hazeModRuntime::allPartItems();
 if(owned.size()<=hazeMerchantParts::maxOwned)for(auto item:owned)row(item,false);
 for(const auto& kit:hazeUpgradeKits::catalog)row(form<RE::TESObjectMISC>(kit.local),true);
 vendorObserved=true;
}
inline bool replaceParts(RE::TESObjectREFR* chest){
 if(!chest)return false;
 const auto products=hazeModRuntime::saleProducts(),owned=hazeModRuntime::allPartItems();
 if(products.size()<hazeMerchantParts::minimumProducts||products.size()>hazeMerchantParts::maxProducts||owned.empty()||owned.size()>hazeMerchantParts::maxOwned){
  if(diagnostic())SKSE::log::error("Haze part restock blocked: incomplete purchase catalog products={} owned={}",products.size(),owned.size());return false;
 }
 // Reject duplicate/missing records before any inventory mutation. Legacy effect
 // items are owned too, so sold/unsold old stock cannot accumulate beside products.
 const auto unique=[](const auto& items){
  for(std::size_t i=0;i<items.size();++i){if(!items[i])return false;
   for(std::size_t j=0;j<i;++j)if(items[j]->GetFormID()==items[i]->GetFormID())return false;
  }return true;
 };
 if(!unique(products)||!unique(owned)){if(diagnostic())SKSE::log::error("Haze part restock blocked: duplicate or null item form");return false;}
 for(auto product:products)if(std::find(owned.begin(),owned.end(),product)==owned.end()){
  if(diagnostic())SKSE::log::error("Haze part restock blocked: product {:08X} is outside the owned catalog",product->GetFormID());return false;
 }
 // every product once per restock - the six core kits and the kits of
 // registered packs (the products are kits only since P5a; at least minimumProducts of them, checked above).
 std::optional<std::vector<std::size_t>> chosen(std::in_place,products.size());
 for(std::size_t i=0;i<products.size();++i)(*chosen)[i]=i;
 std::vector<int> target(owned.size());
 for(auto index:*chosen)target[static_cast<std::size_t>(std::find(owned.begin(),owned.end(),products[index])-owned.begin())]=1;
 const auto result=hazeMerchantParts::replace(target,[&]{
  const auto inventory=chest->GetInventoryCounts();std::vector<int> counts;counts.reserve(owned.size());
  for(auto item:owned){const auto it=inventory.find(item);counts.push_back(it==inventory.end()?0:std::max(0,it->second));}
  return counts;
 },[&](std::size_t i,int n){chest->RemoveItem(owned[i],n,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);},
   [&](std::size_t i,int n){chest->AddObjectToContainer(owned[i],nullptr,n,nullptr);},chosen->size());
 if(result!=hazeMerchantParts::Result::ok){if(diagnostic())SKSE::log::error("Haze part restock failed: result={} (will retry; other stock preserved)",static_cast<int>(result));return false;}
 std::string ids;for(auto index:*chosen)ids+=std::format("{}{:08X}",ids.empty()?"":",",products[index]->GetFormID());
 HAZE_DIAG_INFO("Haze part restock: {} distinct products={}",chosen->size(),ids);
 return true;
}
inline void equip(RE::Actor* actor) {
 if(!actor||actor->IsDead())return;
 if(actor->IsPlayerTeammate())return;   // a follower keeps the gear the player gave her
 auto gun=form<RE::TESObjectWEAP>(hazeGun::npcGun());   // gun table npcGun
 auto ammo=form<RE::TESAmmo>(hazeAmmo::standard(0));auto em=RE::ActorEquipManager::GetSingleton();
 if(!gun||!ammo||!em)return;
 auto inventory=actor->GetInventoryCounts();
 // Only equip the loadout present on the NPC. No infinite ammunition injection.
 if(inventory[ammo]>0&&actor->GetCurrentAmmo()!=ammo)em->EquipObject(actor,ammo,nullptr,1,nullptr,true,true,false);
 if(inventory[gun]>0&&actor->GetEquippedObject(false)!=gun)em->EquipObject(actor,gun,nullptr,1,nullptr,true,true,false);
}
inline Progress currentProgress(RE::PlayerCharacter* player){
 // The merchant may start while missing combat ammo keeps Main not ready.
 // Read the actual optional module here instead of depending on combat init.
 const auto d=RE::TESDataHandler::GetSingleton();
 const auto skillFile=d?d->LookupModByName("Haze_Arsenal_Marksmanship.esp"):nullptr;
 const bool installed=activeProgressModule(skillFile!=nullptr,skillFile?skillFile->compileIndex:0xFF);
 const auto level=installed?d->LookupForm<RE::TESGlobal>(0x800,"Haze_Arsenal_Marksmanship.esp"):nullptr;
 const float value=level?level->value:0.f;
 return {player?player->GetLevel():0u,installed,
  std::isfinite(value)&&value>0?static_cast<unsigned>(std::min(value,100000.f)):0u};
}
// (헤이즈 동료화): Haze joins as a vanilla follower (Skyrim DialogueFollower). Haze_Arsenal.esp: topic
// HazeTopic_002441 (after the intro; hidden 7 game days after a refusal by GLOB HazeRecruitRetryDay 002306) with INFO 002641
// (the player already has a follower), 002642 (joins) and 002643 (refuses), chosen by GLOB HazeRecruitRoll 002305, which is
// rolled here each time a dialogue with her opens: 10 / 33 / 66 / 100 % by Marksmanship level 0-24 / 25-49 / 50-74 / 75+
// (the player's vanilla Archery without the Marksmanship module). Her Archery = 80 + 0.5 per player level, at most 100.
inline unsigned recruitSkill(const Progress& p){
 if(p.marksmanship)return p.marksmanshipLevel;
 const auto pl=RE::PlayerCharacter::GetSingleton();
 const float v=pl?pl->AsActorValueOwner()->GetBaseActorValue(RE::ActorValue::kArchery):0.f;
 return std::isfinite(v)&&v>0?static_cast<unsigned>(v):0u;
}
inline void companionStats(RE::Actor* a){
 if(!a||a->GetActorBase()!=form<RE::TESNPC>(0x2200))return;
 const auto p=RE::PlayerCharacter::GetSingleton();const float want=hazeNpc::companionArchery(p?p->GetLevel():1u);
 auto av=a->AsActorValueOwner();const float had=av->GetBaseActorValue(RE::ActorValue::kArchery);
 if(std::abs(had-want)>.01f){av->SetBaseActorValue(RE::ActorValue::kArchery,want);HAZE_DIAG_INFO("Haze companion Archery {:.1f} -> {:.1f} (player level {})",had,want,p?p->GetLevel():1u);}
}
inline void rollRecruit(){
 const auto g=form<RE::TESGlobal>(0x2305);if(!g)return;
 const auto progress=currentProgress(RE::PlayerCharacter::GetSingleton());const auto skill=recruitSkill(progress);
 const float chance=hazeNpc::recruitChance(skill);
 static std::mt19937 rng{std::random_device{}()};const bool join=std::uniform_real_distribution<float>(0.f,1.f)(rng)<chance;
 g->value=join?1.f:0.f;
 HAZE_DIAG_INFO("Haze recruit roll: {} {} chance={:.0f}% -> {}",progress.marksmanship?"Marksmanship":"Archery",skill,chance*100.f,join?"joins":"refuses");
}
struct BuybackRotation {
 RE::TESObjectREFR::InventoryCountMap counts;
 bool handled=false;
};
inline BuybackRotation rotateBuybackStock(
 RE::TESObjectREFR* chest,RE::TESFaction* faction,
 const std::array<RE::TESObjectWEAP*,merchantGuns.size()>& guns,
 const std::array<RE::TESAmmo*,hazeAmmo::count>& normal,
 const std::array<RE::TESAmmo*,hazeAmmo::count>& silver,
 const std::array<RE::TESObjectMISC*,hazeUpgradeKits::catalog.size()>& kits,
 RE::TESObjectMISC* gold,bool silverUnlocked){
 // Only the dedicated hidden Haze vendor chest is eligible. Never remove
 // inventory from the NPC or from a different chest selected by an override.
 const auto base=form<RE::TESObjectCONT>(0x2205);
 const auto actor=merchant();
 const auto activeFaction=actor?actor->GetActorRuntimeData().vendorFaction:nullptr;
 if(!base||!actor||chest->GetBaseObject()!=base||chest->GetFactionOwner()!=faction||
    faction->vendorData.merchantContainer!=chest||(activeFaction&&activeFaction!=faction)){
  if(diagnostic())SKSE::log::warn("Haze vendor buyback rotation skipped: dedicated merchant chest ownership not verified");
  return {chest->GetInventoryCounts(),false};
 }
 const auto parts=hazeModRuntime::allPartItems();
 const auto contains=[](const auto& stock,RE::TESBoundObject* item){
  return std::any_of(stock.begin(),stock.end(),[item](auto* entry){return entry==item;});
 };
 const auto inventory=chest->GetInventory();
 RE::TESObjectREFR::InventoryCountMap counts;
 struct Removal{RE::TESBoundObject* item;int before,requested;};
 std::vector<Removal> removals;
 for(const auto& [item,entry]:inventory){
  if(!item)continue;
  const auto& [count,data]=entry;
  counts.emplace(item,count);
  const bool kit=contains(kits,item);
  // Keep authored add-on stock, leveled entries and quest objects. The two
  // authored Haze upgrade kits are explicit members of the daily native stock.
  const bool protectedEntry=!data||data->IsQuestObject()||data->IsLeveled()||
   (!kit&&base->GetObjectCount(item)>0);
  DailyStockKind kind=DailyStockKind::buyback;
  if(item==gold||item->GetFormID()==0xF||contains(parts,item))kind=DailyStockKind::partsOrGold;
  else if(kit||contains(guns,item))kind=DailyStockKind::gunOrKit;
  else if(contains(normal,item))kind=DailyStockKind::normalAmmo;
  else if(contains(silver,item))kind=DailyStockKind::silverAmmo;
  const auto amount=dailyBuybackRemoval(kind,count,protectedEntry,silverUnlocked);
  if(amount>0)removals.push_back({item,count,amount});
 }
 if(removals.empty())return {std::move(counts),true};
 for(const auto& removal:removals)
  chest->RemoveItem(removal.item,removal.requested,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);
 counts=chest->GetInventoryCounts();
 std::int64_t requested=0,confirmed=0;
 unsigned incomplete=0;
 for(const auto& removal:removals){
  const auto found=counts.find(removal.item);
  const int after=found==counts.end()?0:std::max(0,found->second);
  const auto removed=std::clamp(removal.before-after,0,removal.requested);
  requested+=removal.requested;confirmed+=removed;
  if(removed<removal.requested)++incomplete;
 }
 // A failed removal must not erase healthy deliveries, and no residual
 // cleanup is carried into later refreshes after the player can trade again.
 HAZE_DIAG_INFO("Haze vendor buyback rotation: entries={} requested={} removed={} incomplete={}",
  removals.size(),requested,confirmed,incomplete);
 return {std::move(counts),true};
}
inline bool refreshOnce(std::uint32_t reasons){
 auto player=RE::PlayerCharacter::GetSingleton();auto calendar=RE::Calendar::GetSingleton();
 auto chest=form<RE::TESObjectREFR>(0x2209);auto faction=form<RE::TESFaction>(0x2202);
 if(!player||!calendar||!chest||!faction){
  if(diagnostic())SKSE::log::error("Haze vendor refresh blocked: reasons={:X} player={} calendar={} chest={} faction={} attempt={}",reasons,player!=nullptr,calendar!=nullptr,chest!=nullptr,faction!=nullptr,refreshGate.attempts);
  return false;
 }
 const float now=calendar->GetDaysPassed();
 if(!std::isfinite(now)||now<0||static_cast<double>(now)>=static_cast<double>(std::numeric_limits<std::uint32_t>::max())){
  if(diagnostic())SKSE::log::error("Haze vendor refresh blocked: invalid game day {}",now);return false;
 }
 const auto d=RE::TESDataHandler::GetSingleton();
 const auto progress=currentProgress(player);
 const auto skill=progress.marksmanship&&d?d->LookupForm<RE::TESGlobal>(0x800,"Haze_Arsenal_Marksmanship.esp"):nullptr;
 if(progress.marksmanship&&(!skill||!std::isfinite(skill->value)||skill->value<0)){
  if(diagnostic())SKSE::log::error("Haze vendor refresh blocked: Marksmanship module present but level GLOB 000800 absent/invalid");return false;
 }
 restoreItemKeywords();
 // A missing individual row never cancels another row's verified delivery.
 std::array<RE::TESObjectWEAP*,merchantGuns.size()> guns{};
 std::array<RE::TESAmmo*,hazeAmmo::count> normal{},silver{};
 for(unsigned i=0;i<guns.size();++i){guns[i]=form<RE::TESObjectWEAP>(merchantGuns[i].local);
  if(!guns[i]&&merchantGuns[i].available)missing("WEAP",merchantGuns[i].local);}
 for(unsigned c=0;c<hazeAmmo::count;++c){
  normal[c]=form<RE::TESAmmo>(hazeAmmo::standard(c));silver[c]=form<RE::TESAmmo>(hazeAmmo::silver(c));
  if(!normal[c])missing("AMMO standard",hazeAmmo::standard(c));if(!silver[c])missing("AMMO silver",hazeAmmo::silver(c));
 }
 const auto gold=RE::TESForm::LookupByID<RE::TESObjectMISC>(0xF);if(!gold)missing("gold",0xF);
 std::array<RE::TESObjectMISC*,hazeUpgradeKits::catalog.size()> kits{};
 for(unsigned i=0;i<kits.size();++i){kits[i]=form<RE::TESObjectMISC>(hazeUpgradeKits::catalog[i].local);if(!kits[i])missing("upgrade kit",hazeUpgradeKits::catalog[i].local);}
 const auto silverGlobal=form<RE::TESGlobal>(0x2302);
 const bool silverEligible=silverGlobal&&silverGlobal->value>=1;
 const bool previouslyInitialized=state.initialized;
 const auto plan=scheduleSupply(state,supply,now,progress,silverEligible);
 if(plan.normal)ammoMigrated=true; // receipts carry any remaining failure; no legacy on-load refill
 if(hazeMerchantParts::due(partsReady,plan.gold))partsReady=false;
 faction->vendorData.lastDayReset=static_cast<std::uint32_t>(now); // Haze-only clock
 const auto eligible=eligibleGuns(progress);
 // this cycle's guns - at most 20 per tier, random from the unlocked core and SHOP pack guns,
 // seeded by the saved cycle day (the same list until the next cycle). Receipts stay only for the picked guns.
 std::uint64_t pickedCore=0;std::vector<bool> pickedPack(hazeRegistry::extraCount,false);
 {
  std::vector<unsigned> tiers(merchantGuns.size()+hazeRegistry::extraCount,0);
  for(unsigned i=0;i<merchantGuns.size();++i)if(guns[i]&&(eligible&(std::uint64_t{1}<<i)))tiers[i]=saleTier(merchantGuns[i].level);
  for(std::size_t k=0;k<hazeRegistry::extraCount;++k)
   if(const auto* s=hazePacks::shop(hazeRegistry::originals+k);s&&hazeRegistry::extraForms[k]&&tierUnlocked(s->tier,progress))tiers[merchantGuns.size()+k]=s->tier;
  const auto picks=dailyGunPicks(tiers,daySeed(state.goldGunDay));
  unsigned offered[4]{},picked[4]{};
  for(std::size_t i=0;i<tiers.size();++i)if(tiers[i]){++offered[tiers[i]];if(picks[i])++picked[tiers[i]];}
  for(unsigned i=0;i<merchantGuns.size();++i)if(picks[i])pickedCore|=std::uint64_t{1}<<i;
  for(std::size_t k=0;k<hazeRegistry::extraCount;++k)pickedPack[k]=picks[merchantGuns.size()+k];
  supply.pendingGuns&=pickedCore;
  // test builds list the unlocked guns per tier, core and pack apart, picked ones marked '*' - on a
  // new cycle or when the unlocked counts change (Marksmanship raised); not counted in the 64 diagnostic lines.
  if(hazeDiagOn())if(stockListLogs<16&&(plan.gold||!std::equal(std::begin(offered),std::end(offered),stockListOffered.begin()))){
   ++stockListLogs;std::copy(std::begin(offered),std::end(offered),stockListOffered.begin());
   const auto name=[](const RE::TESForm* f){const char* n=f?f->GetName():nullptr;return std::string(n&&*n?n:"-");};
   for(unsigned t=1;t<=3;++t){std::string core,pack;unsigned nc=0,np=0;
    for(unsigned i=0;i<merchantGuns.size();++i)if(tiers[i]==t){++nc;core+=std::format("{}{}{:08X} {}",core.empty()?"":", ",picks[i]?"*":"",guns[i]->GetFormID(),name(guns[i]));}
    for(std::size_t k=0;k<hazeRegistry::extraCount;++k)if(tiers[merchantGuns.size()+k]==t){const auto* f=hazeRegistry::extraForms[k];++np;
     pack+=std::format("{}{}{:08X} {}",pack.empty()?"":", ",picks[merchantGuns.size()+k]?"*":"",f?f->GetFormID():0u,name(f));}
    HAZE_DIAG_INFO("Haze vendor gun list T{} (marksmanship={} level={} playerLevel={} cycleDay={:.3f}): core {} [{}] pack {} [{}] (* = in stock this cycle)",
     t,progress.marksmanship,progress.marksmanshipLevel,progress.playerLevel,state.goldGunDay,nc,core,np,pack);}
  }
  if(plan.gold&&diagnostic())HAZE_DIAG_INFO("Haze vendor daily guns (max {} per tier): T1 {}/{} T2 {}/{} T3 {}/{} cycleDay={:.6f}",
   dailyGunsPerTier,picked[1],offered[1],picked[2],offered[2],picked[3],offered[3],state.goldGunDay);
 }
 const auto stock=rotateBuybacks(previouslyInitialized,plan)?
  rotateBuybackStock(chest,faction,guns,normal,silver,kits,gold,state.silverUnlocked!=0):
  BuybackRotation{chest->GetInventoryCounts(),false};
 const auto& before=stock.counts;
 const auto count=[](const auto& inventory,RE::TESBoundObject* item){
  if(!item)return 0;const auto at=inventory.find(item);return at==inventory.end()?0:std::max(0,at->second);
 };
 struct Attempt {RE::TESBoundObject* item;unsigned kind,index;int before,requested;std::int32_t* debt;};
 std::vector<Attempt> attempts;attempts.reserve(merchantGuns.size()+hazeAmmo::count*2+3);
 std::vector<RE::TESBoundObject*> removed;
 const auto removeLocked=[&](RE::TESBoundObject* item){
  const auto n=count(before,item);if(!n)return;
  const auto itemInventory=chest->GetInventory([item](RE::TESBoundObject& entry){return &entry==item;},true);
  const auto found=itemInventory.find(item);
  if(found==itemInventory.end()||!found->second.second||found->second.second->IsQuestObject())return;
  chest->RemoveItem(item,n,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);removed.push_back(item);
 };
 if(!stock.handled&&!retiredStockPurged)for(unsigned i=0;i<guns.size();++i)
  if(guns[i]&&(!merchantGuns[i].available||!(eligible&(std::uint64_t{1}<<i)))){
   removeLocked(guns[i]);
  }
 if(!stock.handled)for(unsigned i=0;i<kits.size();++i)
  if(kits[i]&&!tierUnlocked(hazeUpgradeKits::catalog[i].nextTier,progress))removeLocked(kits[i]);
 const auto add=[&](RE::TESBoundObject* item,unsigned kind,unsigned index,std::int32_t* debt,int target){
  if(!item)return;
  const int n=count(before,item);
  const int wanted=debt?supplyRequest(*debt,n,target):topup(n,target);
  if(!wanted){if(kind==0)confirmGun(state,supply,index);if(kind==1)confirmKit(supply,index);if(kind==5&&index<packOfferedDay.size())packOfferedDay[index]=state.goldGunDay;return;}
  attempts.push_back({item,kind,index,n,wanted,debt});
  chest->AddObjectToContainer(item,nullptr,wanted,nullptr);
 };
 for(unsigned i=0;i<guns.size();++i)if(supply.pendingGuns&(std::uint64_t{1}<<i))add(guns[i],0,i,nullptr,1);
 for(unsigned c=0;c<hazeAmmo::count;++c){
  if(supply.normalDebt[c])add(normal[c],2,c,&supply.normalDebt[c],ammoTarget);
  if(supply.silverDebt[c])add(silver[c],3,c,&supply.silverDebt[c],ammoTarget);
 }
 if(supply.goldDebt)add(gold,4,0,&supply.goldDebt,goldTarget);
 for(unsigned i=0;i<kits.size();++i)if(supply.pendingKits&(1u<<i))add(kits[i],1,i,nullptr,1);
 // N1: Haze's Gun Guide (1000 gold) - one copy in stock from the T3 rule (Marksmanship 50, or level 15 without it).
 if(hazeNpc::guide&&tierUnlocked(3,progress))add(hazeNpc::guide,6,0,nullptr,1);
 // P2: unlocked SHOP pack guns, one copy on the daily gun restock (the buyback rotation of the same
 // refresh has removed yesterday's copy). a picked gun whose copy this cycle is not confirmed yet
 // (unlocked mid-cycle, a failed add) is added on the next refresh; the first refresh after a load only records the cycle.
 if(packOfferedDay.size()<hazeRegistry::extraCount)packOfferedDay.resize(hazeRegistry::extraCount,-1.f);
 for(std::size_t k=0;k<hazeRegistry::extraCount;++k)
  if(const auto* s=hazePacks::shop(hazeRegistry::originals+k);s&&hazeRegistry::extraForms[k]&&tierUnlocked(s->tier,progress)&&pickedPack[k]){   // picked this cycle
   if(plan.gold||(packSessionPrimed&&packOfferedDay[k]!=state.goldGunDay))add(hazeRegistry::extraForms[k],5,static_cast<unsigned>(k),nullptr,1);
   else if(!packSessionPrimed)packOfferedDay[k]=state.goldGunDay;
  }
 packSessionPrimed=true;
 // Exactly one post-supply snapshot for all independent forms. Never infer
 // success from the void AddObjectToContainer call itself.
 const auto after=attempts.empty()&&removed.empty()?before:chest->GetInventoryCounts();
 bool packRetry=false;
 int requested=0,confirmed=0;unsigned failures=0;
 for(const auto& attempt:attempts){
  const int n=count(after,attempt.item);requested+=attempt.requested;
  const int got=attempt.debt?confirmSupply(*attempt.debt,attempt.before,n,attempt.requested):
   static_cast<int>(std::clamp<std::int64_t>(static_cast<std::int64_t>(n)-attempt.before,0,attempt.requested));
  confirmed+=got;
  if(got==attempt.requested){if(attempt.kind==0)confirmGun(state,supply,attempt.index);if(attempt.kind==1)confirmKit(supply,attempt.index);
   if(attempt.kind==5&&attempt.index<packOfferedDay.size())packOfferedDay[attempt.index]=state.goldGunDay;}
  else {if(attempt.kind==5)packRetry=true;++failures;if(diagnostic())SKSE::log::warn("Haze vendor supply incomplete: form={:08X} kind={} before={} attempted={} after={} confirmed={} remaining={}",attempt.item->GetFormID(),attempt.kind,attempt.before,attempt.requested,n,got,attempt.debt?*attempt.debt:1);}
 }
 bool removalComplete=true;for(auto item:removed)if(count(after,item)>0)removalComplete=false;
 if(removalComplete)retiredStockPurged=true;
 if(!partsReady)partsReady=replaceParts(chest);
 const bool complete=!hasPendingSupply(supply)&&partsReady&&removalComplete&&!packRetry;   // a failed pack copy retries
 if(diagnostic())HAZE_DIAG_INFO("Haze vendor verified refresh: reasons={:X} day={:.6f} playerLevel={} marksmanship={} marksmanshipLevel={} eligible={:X} completed={:X} pendingGuns={:X} normalDue={} silverDue={} dailyDue={} attempts={} attemptedUnits={} confirmedUnits={} failedItems={} complete={}",
  reasons,now,progress.playerLevel,progress.marksmanship,progress.marksmanshipLevel,eligible,state.gunMask,supply.pendingGuns,plan.normal,plan.silver,plan.gold,attempts.size(),requested,confirmed,failures,complete);
 return complete;
}
inline void drainRefresh(){
 const auto now=realNow();if(!running||!refreshGate.due(now))return;
 const auto ui=RE::UI::GetSingleton();
 if(ui&&(ui->IsMenuOpen(RE::MainMenu::MENU_NAME)||ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME))){
  refreshGate.waitForBarter(now);return; // queued cancellation must not race a menu/loading transition
 }
 if(ui&&ui->IsMenuOpen(RE::BarterMenu::MENU_NAME)){
  if(!refreshGate.barterNotice&&diagnostic()){HAZE_DIAG_INFO("Haze vendor refresh deferred: barter owns inventory entries; reasons={:X}",refreshGate.reasons);refreshGate.barterNotice=true;}
  refreshGate.waitForBarter(now);return;
 }
 if(!refreshGate.take(now))return;
 // UI absence is transient, but never safe enough to mutate inventory.
 if(!ui&&diagnostic())SKSE::log::warn("Haze vendor refresh blocked: UI unavailable attempt={}",refreshGate.attempts);
 const bool complete=ui&&refreshOnce(refreshGate.reasons);
 refreshGate.finish(complete,now);
 if(!complete&&refreshGate.attempts==RefreshGate::retryLimit&&diagnostic())
  SKSE::log::warn("Haze vendor automatic retry limit reached; unfinished receipts retained, next explicit Haze/progress event can retry");
}
inline void requestRefresh(RefreshReason reason){refreshGate.request(generation.load(),reason,realNow());}
inline void refresh(const char* reason="activation"){
 std::scoped_lock guard(mutex);if(!running)return;
 requestRefresh(std::string_view(reason)=="activation"?RefreshReason::activation:RefreshReason::command);drainRefresh();
}
inline void tickRefresh(float){std::scoped_lock guard(mutex);drainRefresh();}
inline void actorLoaded(RE::FormID id) {
 if(!running)return;auto actor=RE::TESForm::LookupByID<RE::Actor>(id);if(!actor)return;
 auto base=actor->GetActorBase();
 if(base!=form<RE::TESNPC>(0x2200)&&base!=form<RE::TESNPC>(0x2201)){
  // another mod's HazeNpcGunInfinite companion - its record's Haze rounds leave (hidden companion ammunition)
  if(!actor->IsDead()&&hazeNpc::infiniteCompanion(actor)){hazeNpc::hazeRounds(actor,actor->IsInCombat(),false,true);hazeNpc::track(actor);}
  return;
 }
 hazeNpc::giveToken(actor);equip(actor);hazeNpc::hazeRounds(actor,actor->IsInCombat(),false,true);hazeNpc::track(actor);companionStats(actor);   // hazeRounds; recover
    // companionStats   // N1: Haze's own NPCs carry the hidden token
 if(base==form<RE::TESNPC>(0x2201)&&!actor->IsDead())actor->StartCombat(RE::PlayerCharacter::GetSingleton());
}
inline void queueActor(RE::Actor* actor){
 if(!running||!hazeNpc::eligible(actor))return;
 hazeNpc::track(actor); // Register before asynchronous 3D load, never depend on a single load event.
 if(pendingActors.size()<32)pendingActors.try_emplace(actor->GetFormID(),0.f);
}
inline void tickActors(float dt){
 if(!running||pendingActors.empty()||!std::isfinite(dt)||dt<=0)return;
 actorPoll+=std::min(dt,.1f);if(actorPoll<.1f)return;dt=actorPoll;actorPoll=0;
 std::erase_if(pendingActors,[dt](auto& entry){
  auto actor=RE::TESForm::LookupByID<RE::Actor>(entry.first);
  if(!actor||actor->IsDead())return true;
  if(actor->Is3DLoaded()){actorLoaded(entry.first);HAZE_DIAG_INFO("Haze NPC prepared actor={:08X} base={:08X}",entry.first,actor->GetActorBase()->GetFormID());return true;}
  entry.second+=dt;return entry.second>60.f;
 });
}
inline void suspend(){
 std::scoped_lock guard(mutex);running=false;const auto epoch=++generation;refreshGate.reset(epoch);pendingActors.clear();actorPoll=0;
 {std::scoped_lock inboxGuard(loadedInboxMutex);loadedInbox={};}
}
struct Events:RE::BSTEventSink<RE::TESActivateEvent>,RE::BSTEventSink<RE::TESObjectLoadedEvent>,RE::BSTEventSink<RE::MenuOpenCloseEvent> {
 RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* e,RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override {
  if(!e)return RE::BSEventNotifyControl::kContinue;
  // Event threads copy immutable event data and a session token only. Every
  // target, player, UI and inventory query below happens on the main task.
  const std::string name=e->menuName.c_str();const bool opening=e->opening;
  const auto epoch=generation.load();const auto startup=(name=="Main Menu"&&opening&&startupBoundary)?startupBoundary():0;
  if(name!="Main Menu"&&name!="Dialogue Menu"&&name!="Console"&&name!="StatsMenu"&&name!=RE::BarterMenu::MENU_NAME)return RE::BSEventNotifyControl::kContinue;
  SKSE::GetTaskInterface()->AddTask([name,opening,epoch,startup]{
   if(epoch!=generation.load())return;
   if(name=="Main Menu"&&opening){
    if(startupBoundary&&startup!=startupBoundary())return;
    if(onMainMenu)onMainMenu(startup);suspend();return;
   } // callback outside merchant lock; an old close task cannot suspend a newer startup
   std::scoped_lock guard(mutex);if(epoch!=generation.load()||!running)return;
   const auto ui=RE::UI::GetSingleton();if(!ui)return;
   if(name==RE::BarterMenu::MENU_NAME){
    if(opening){
     // A rapid open/close already gone by this task has no reliable owner.
     // Never infer ownership from a stale target handle after close.
     if(ui->IsMenuOpen(RE::BarterMenu::MENU_NAME)){
      const auto target=RE::TESObjectREFR::LookupByHandle(RE::BarterMenu::GetTargetRefHandle());
      const bool ours=target&&target.get()==merchant();
      refreshGate.barterOpened(epoch,ours,realNow());
      if(ours)observeBarterInventory();
     }
    }else refreshGate.barterClosed(epoch,realNow());
    return;
   }
   if(name=="Dialogue Menu"&&opening){
    auto topic=RE::MenuTopicManager::GetSingleton();const auto actor=merchant();if(!actor||!topic||topic->speaker.get().get()!=actor)return;
    companionStats(actor);rollRecruit();   // before the player picks a topic
    requestRefresh(RefreshReason::dialogue);
   }else if(!opening&&(name=="Console"||name=="StatsMenu"))requestRefresh(RefreshReason::progress);
   drainRefresh();
  });
  return RE::BSEventNotifyControl::kContinue;
 }
 RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* e,RE::BSTEventSource<RE::TESActivateEvent>*) override {
  if(e){const auto activated=e->objectActivated;const auto action=e->actionRef;const auto epoch=generation.load();
   SKSE::GetTaskInterface()->AddTask([activated,action,epoch]{
    std::scoped_lock guard(mutex);if(epoch!=generation.load()||!running)return;
    const auto actor=merchant();
    if(actor&&activated.get()==actor&&action.get()==RE::PlayerCharacter::GetSingleton()){
     requestRefresh(RefreshReason::activation);drainRefresh();
    }
   });
  }
  return RE::BSEventNotifyControl::kContinue;
 }
 RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* e,RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override {
  if(running&&e&&e->loaded){const auto id=e->formID;const auto epoch=generation.load();
   bool schedule=false;
   {std::scoped_lock inboxGuard(loadedInboxMutex);if(epoch==generation.load()&&running)schedule=loadedInbox.push(id);}
   if(schedule)SKSE::GetTaskInterface()->AddTask([epoch]{
    LoadedReferenceBatch batch;
    {std::scoped_lock inboxGuard(loadedInboxMutex);if(epoch!=generation.load()||!running)return;batch=loadedInbox;loadedInbox={};}
    for(unsigned i=0;i<batch.size;++i)actorLoaded(batch.ids[i]);
   });
  }
  return RE::BSEventNotifyControl::kContinue;
 }
};
inline Events events;
inline void init(){
 if(registered)return;auto s=RE::ScriptEventSourceHolder::GetSingleton();auto ui=RE::UI::GetSingleton();
 if(!s||!ui)return;
 s->AddEventSink<RE::TESActivateEvent>(&events);s->AddEventSink<RE::TESObjectLoadedEvent>(&events);ui->AddEventSink<RE::MenuOpenCloseEvent>(&events);registered=true;
}
inline void begin(){
 std::scoped_lock guard(mutex);if(running)return;
 vendorObserved=false;running=true;refreshGate.reset(generation.load(),true);
 diagnosticLines=0;missingReported.clear();keywordCheckReported=false;requestRefresh(RefreshReason::session);
 SKSE::GetTaskInterface()->AddTask([epoch=generation.load()]{
  if(epoch!=generation.load()||!running)return;
  init();
  {std::scoped_lock guard(mutex);if(epoch!=generation.load()||!running)return;drainRefresh();queueActor(merchant());}
  if(auto list=RE::ProcessLists::GetSingleton())list->ForEachHighActor([](RE::Actor* actor){queueActor(actor);return RE::BSContainer::ForEachResult::kContinue;});
 });
}
inline void reset(){
 suspend();std::scoped_lock guard(mutex);ammoMigrated=false;retiredStockPurged=false;partsReady=false;vendorObserved=false;state={};supply={};
 packOfferedDay.clear();packSessionPrimed=false;stockListLogs=0;stockListOffered={};
}
inline void save(SKSE::SerializationInterface* s){
 std::scoped_lock guard(mutex);const SavedStateV6 saved{state,ammoMigrated?1u:0u,partsReady?1u:0u,supply};
 if(state.initialized&&(!s->OpenRecord(record,6)||!s->WriteRecordData(&saved,sizeof(saved))))SKSE::log::error("Haze vendor state save failed");
}
inline void load(SKSE::SerializationInterface* s,unsigned version,unsigned size){
 std::scoped_lock guard(mutex);std::array<std::byte,sizeof(SavedStateV6)> bytes{};
 if(size>bytes.size()||s->ReadRecordData(bytes.data(),size)!=size){SKSE::log::warn("Haze vendor save rejected: version={} size={}",version,size);return;}
 const auto saved=decodeSupplySaved(version,bytes.data(),size);
 if(!saved){SKSE::log::warn("Haze vendor save rejected: invalid version/layout/debt version={} size={}",version,size);return;}
 state=saved->merchant;ammoMigrated=saved->ammoMigrated!=0;partsReady=saved->partsReady!=0;supply=saved->supply;
 SKSE::log::info("Haze vendor save loaded: version={} acknowledged={:X} pendingGuns={:X} pendingSupply={} goldGunDay={:.6f} legacySoldOutPreserved={}",version,state.gunMask,supply.pendingGuns,hasPendingSupply(supply),state.goldGunDay,version<6);
}

inline bool command(int mode) {
 auto p=RE::PlayerCharacter::GetSingleton();auto console=RE::ConsoleLog::GetSingleton();if(!running||!p)return false;
 if(mode==7){
  auto base=form<RE::TESNPC>(0x2201);if(!base)return false;
  auto pos=p->GetPosition();auto angle=p->GetAngleZ();pos.x+=std::sin(angle)*450;pos.y+=std::cos(angle)*450;
  auto handle=RE::TESDataHandler::GetSingleton()->CreateReferenceAtLocation(base,pos,p->GetAngle(),p->GetParentCell(),p->GetWorldspace(),nullptr,nullptr,RE::ObjectRefHandle(),false,true);
  auto ref=handle.get();auto a=ref?ref->As<RE::Actor>():nullptr;if(!a)return false;
  auto id=a->GetFormID();queueActor(a);
  if(console)console->Print("Haze HOSTILE test copy: %08X. HK416 + 100 Standard Assault ammo. Native 30-round magazine / 3-shot bursts. Wootest 10 = NPC status. Original merchant unchanged.",id);
  HAZE_DIAG_INFO("Haze hostile test copy created {:08X}",id);return true;
 }
 if(mode==8||mode==9){
  auto a=merchant();auto target=mode==8?static_cast<RE::TESObjectREFR*>(p):form<RE::TESObjectREFR>(0x2207);if(!a||!target)return false;
  if(a->IsDisabled())a->Enable(false);
  a->MoveTo(target);
  if(mode==8){auto pos=p->GetPosition();float yaw=p->GetAngleZ();pos.x+=std::sin(yaw)*150;pos.y+=std::cos(yaw)*150;a->SetPosition(pos,true);}
  refresh();auto id=a->GetFormID();SKSE::GetTaskInterface()->AddTask([id,epoch=generation.load()]{if(epoch==generation.load())actorLoaded(id);});
  if(console)console->Print(mode==8?"Original friendly Haze moved here (%08X). Talk to trade. Wootest 9 returns her to the inn.":"Original Haze returned to Sleeping Giant Inn (%08X).",id);
  return true;
 }
 return false;
}
}
