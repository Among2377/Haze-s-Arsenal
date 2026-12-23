#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "RegistryPolicy.h"
#include "GunPacks.h"
#include <RE/Skyrim.h>
#include <unordered_map>
#include <unordered_set>

// runtime half of the keyword registry. Built ONCE at DataLoaded,
// before any other system reads weapons, then frozen (no hot reload: in-flight
// shells keep pointers to settings). Originals keep their fixed rows and the
// existing ready check; their keywords are only checked and logged. Every extra
// weapon is optional and is rejected alone.
// Lookups after load are read-only (pointer hash) and need no lock.
namespace hazeRegistry {
inline std::array<RE::TESObjectWEAP*,originals> originalForms{};
inline std::array<RE::TESObjectWEAP*,extraCapacity> extraForms{};
inline std::array<std::uint8_t,extraCapacity> extraProfiles{};
inline std::size_t extraCount=0;
inline std::unordered_map<const RE::TESObjectWEAP*,std::uint16_t> slotMap;
inline std::size_t rejected=0,mismatched=0;
inline bool keywordsPresent=false;

constexpr std::size_t profileOfSlot(std::size_t slot){return slot<originals?slot:slot<slots?extraProfiles[slot-originals]:0;}
inline std::optional<std::size_t> slotOf(const RE::TESForm* form){
 auto w=form?form->As<RE::TESObjectWEAP>():nullptr;if(!w)return std::nullopt;
 auto found=slotMap.find(w);if(found==slotMap.end())return std::nullopt;return found->second;
}
// Original row whose behaviour this weapon uses, or nullopt (not a Haze gun).
inline std::optional<std::size_t> profileOf(const RE::TESForm* form){auto s=slotOf(form);if(!s)return std::nullopt;return profileOfSlot(*s);}
// a core gun whose model a pack replaced (REPLACE), and the pack entry of a weapon's model.
inline bool replaced(const RE::TESForm* form){auto s=slotOf(form);return s&&hazePacks::replacedSlot(*s);}
inline const hazePack::Gun* packModel(const RE::TESForm* form){auto s=slotOf(form);return s?hazePacks::modelOf(*s):nullptr;}
inline void build(){
 auto d=RE::TESDataHandler::GetSingleton();if(!d)return;
 slotMap.clear();extraCount=0;rejected=0;mismatched=0;extraForms.fill(nullptr);hazePacks::gunOf.fill(-1);hazePacks::replaceOf.fill(-1);hazePacks::replaced=hazePacks::replaceRefused=0;
 std::unordered_set<const RE::TESObjectWEAP*> originalSet;
 for(std::size_t i=0;i<originals;++i){
  // Reserved rows preserve current profile/keyword indices, never resolve deleted ESP forms.
  originalForms[i]=retired(variants[i].id)||removed(variants[i].id)?nullptr:d->LookupForm<RE::TESObjectWEAP>(variants[i].id,variants[i].owner);
  if(originalForms[i]){slotMap.emplace(originalForms[i],static_cast<std::uint16_t>(i));originalSet.insert(originalForms[i]);}
 }
 // User decision: Haze guns take no vanilla enchantment. The ESP already
 // carries MagicDisallowEnchanting; adding it here also covers an outdated patch
 // that overrides a gun record. Done once, before any menu can open.
 auto noEnchant=d->LookupForm<RE::BGSKeyword>(0x0C27BD,"Skyrim.esm");
 std::size_t enchantBlocked=0;
 auto blockEnchanting=[&](RE::TESObjectWEAP* w){if(noEnchant&&w&&!w->HasKeyword(noEnchant)&&w->AddKeyword(noEnchant))++enchantBlocked;};
 for(std::size_t i=0;i<originals;++i)if(!retired(variants[i].id))blockEnchanting(originalForms[i]);
 if(!noEnchant)SKSE::log::error("Weapon registry: MagicDisallowEnchanting (Skyrim.esm 0C27BD) missing; enchanting not blocked");
 auto managed=d->LookupForm<RE::BGSKeyword>(kwManaged,"Haze_Arsenal.esp");
 keywordsPresent=managed!=nullptr;
 if(!managed){SKSE::log::warn("Weapon registry: originals={} extras=0 enchantBlockAddedAtLoad={} (Haze keyword records absent; keyword checks and extra weapons off)",originalSet.size(),enchantBlocked);return;}
 // Keyword FormID -> dimension value.
 std::unordered_map<RE::FormID,std::pair<char,unsigned>> map;
 auto add=[&](std::uint32_t local,char kind,unsigned value){if(auto k=d->LookupForm<RE::BGSKeyword>(local,"Haze_Arsenal.esp"))map[k->GetFormID()]={kind,value};};
 add(kwManaged,'M',0);
 for(std::size_t i=0;i<originals;++i)if(auto b=baseKeyword(i))add(b,'B',static_cast<unsigned>(i));
 for(unsigned c=0;c<6;++c){add(kwClassFirst+c,'C',c);add(caliberKeyword(c),'D',c);}
 for(unsigned v=0;v<2;++v)add(kwTriggerFirst+v,'T',v);
 for(unsigned v=0;v<3;++v){add(kwActionFirst+v,'A',v);add(kwFeedFirst+v,'F',v);}
 for(unsigned v=0;v<static_cast<unsigned>(Anim::count);++v)add(kwAnimFirst+v,'N',v);
 add(kwBoltAudio,'b',0);add(kwFireOnly,'f',0);add(kwScope,'s',0);add(kwLongGun,'l',0);
 auto tagsOf=[&](RE::TESObjectWEAP* w){
  Tags t;t.isOriginal=originalSet.contains(w);
  for(std::uint32_t i=0;i<w->numKeywords;++i){
   auto k=w->keywords[i];if(!k)continue;
   auto it=map.find(k->GetFormID());if(it==map.end())continue;
   const auto [kind,value]=it->second;
   auto set=[&](auto& slot,auto v){if(slot&&*slot!=v)t.conflict=true;slot=v;};
   switch(kind){
    case 'M':t.managed=true;break;
    case 'B':++t.profiles;t.profile=value;break;
    case 'C':set(t.cls,value);break;case 'D':set(t.caliber,value);break;
    case 'T':set(t.trigger,static_cast<Trigger>(value));break;case 'A':set(t.action,static_cast<Action>(value));break;
    case 'F':set(t.feed,static_cast<Feed>(value));break;case 'N':set(t.anim,static_cast<Anim>(value));break;
    case 'b':t.boltAudio=true;break;case 'f':t.fireOnly=true;break;case 's':t.scope=true;break;case 'l':t.longGun=true;break;
   }
  }
  return t;
 };
 for(std::size_t i=0;i<originals;++i){
  if(!originalForms[i]||retired(variants[i].id))continue;
  if(const auto why=checkOriginal(tagsOf(originalForms[i]),i);why!=Mismatch::none){
   ++mismatched;
   SKSE::log::warn("Weapon registry: original {} {:08X} keywords: {} (fixed row used; check for an outdated patch overriding this weapon)",variants[i].name,originalForms[i]->GetFormID(),text(why));
  }
 }
 for(auto w:d->GetFormArray<RE::TESObjectWEAP>()){
  if(!w||!w->HasKeyword(managed))continue;
  auto t=tagsOf(w);
  if(t.isOriginal)continue;                              // reported above
  if(t.profiles==1&&t.profile<originals&&originalForms[t.profile])t.sameWeaponType=w->GetWeaponType()==originalForms[t.profile]->GetWeaponType();
  const auto why=validate(t,extraCount);
  if(why!=Reject::none){
   ++rejected;
   SKSE::log::warn("Weapon registry rejected {:08X} '{}': {}",w->GetFormID(),w->GetName(),text(why));
   continue;
  }
  const auto k=extraCount++;
  extraForms[k]=w;extraProfiles[k]=static_cast<std::uint8_t>(t.profile);
  slotMap.emplace(w,static_cast<std::uint16_t>(originals+k));
  blockEnchanting(w);
  HAZE_DIAG_INFO("Weapon registry: {:08X} '{}' -> profile {}",w->GetFormID(),w->GetName(),variants[t.profile].name);
 }
 // P1: gun packs (definitions read by hazePacks::load just before). Each gun is accepted or refused alone.
 for(std::size_t gi=0;gi<hazePacks::defined.size();++gi){
  const auto& g=hazePacks::defined[gi];
  if(g.replace){   // same form, same slot - only the new model's data is bound
   auto w=d->LookupForm<RE::TESObjectWEAP>(g.local,g.plugin);const auto row=static_cast<std::size_t>(g.baseRow);
   const auto* last=w?w->GetFile(-1):nullptr;
   const bool installed=d->LookupModByName(g.resource)!=nullptr,winner=last&&hazePack::samePlugin(last->fileName,g.resource);
   bool ambiguous=false;   // the one entry of this gun to bind
   const int pick=w&&last?hazePack::pickReplace(hazePacks::defined,g.plugin,g.local,last->fileName,
    [&](const std::string& r){return d->LookupModByName(r)!=nullptr;},ambiguous):-1;
   const char* why=!w?"target form not found (plugin not loaded or not a weapon)":row>=originals||originalForms[row]!=w?"target is not the active core gun of its row":
    hazePacks::replaceOf[row]>=0?"already replaced":!installed?"resource plugin not installed":
    !winner?"the winning record of the weapon is not the resource plugin's (a later plugin overrides it)":
    pick!=static_cast<int>(gi)?"another text file for the same pack plugin was chosen (newer file)":nullptr;
   if(installed&&pick<0){++hazePacks::replaceWarnings;}   // a loaded pack the core cannot adopt (model / behaviour may differ)
   if(!why&&ambiguous){++hazePacks::replaceWarnings;++hazePacks::replaceConflicts;
    SKSE::log::warn("Gun pack replacement {} {:06X}: several text files name {} - the newest ({}) is used; remove the old pack files",g.plugin,g.local,g.resource,g.origin);}
   if(why){++hazePacks::replaceRefused;SKSE::log::warn("Gun pack replacement refused {} {:06X} ({} via {}): {}; last record: {} - the core gun keeps its own behaviour",
    g.plugin,g.local,g.origin,g.resource,why,last?last->fileName:"-");continue;}
   hazePacks::bindReplace(row,gi);++hazePacks::replaced;
   // G07-OAR-01: an accepted REPLACE carries HazeReplacedModel; the core's single-gun (old model) OAR sets
   // require its absence. A refused / removed pack never adds it, so the core gun keeps every old set.
   if(auto kw=RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSKeyword>(0x354E,"Haze_Arsenal.esp")){if(!w->HasKeyword(kw))w->AddKeyword(kw);}
   else SKSE::log::warn("Gun pack replacement: keyword HazeReplacedModel (Haze_Arsenal.esp 354E) missing - the core's old OAR sets stay active");
   if(g.baseSet)HAZE_DIAG_INFO("Gun pack replacement base values: {:08X} slot {}: {} (pack); other row values stay the core's",row<originalForms.size()&&originalForms[row]?originalForms[row]->GetFormID():0,row,hazePack::baseSummary(g));
   HAZE_DIAG_INFO("Gun pack replacement: {:08X} '{}' slot {} keeps its row, keywords, shop, tier and saves; model data from {} (pose {} muzzle {} magazine {} FO4 looks {})",
    w->GetFormID(),variants[row].name,row,g.resource,g.readyIdle?"ready":"-",g.muzzle?"yes":"-",g.magazine?"pack":"-",g.ext?g.ext->group:"-");
   continue;
  }
  auto w=d->LookupForm<RE::TESObjectWEAP>(g.local,g.plugin);
  const auto base=originalForms[static_cast<std::size_t>(g.baseRow)];
  const char* why=!w?"form not found (plugin not loaded or not a weapon)":originalSet.contains(w)?"is a core gun":slotMap.contains(w)?"already registered by keyword":
   !base?"base gun missing":w->GetWeaponType()!=base->GetWeaponType()?"weapon type differs from the base":extraCount>=extraCapacity?"registry full":nullptr;
  if(why){++hazePacks::refused;SKSE::log::warn("Gun pack refused {} {:06X} '{}' ({}): {}",g.plugin,g.local,g.name,g.origin,why);continue;}
  const auto k=extraCount++;
  extraForms[k]=w;extraProfiles[k]=static_cast<std::uint8_t>(g.baseRow);
  slotMap.emplace(w,static_cast<std::uint16_t>(originals+k));
  blockEnchanting(w);hazePacks::bind(k,gi);++hazePacks::registered;
  // (observation): HazeReplacedModel now marks every gun whose model / behaviour the pack owns -
  // an accepted REPLACE (above) and every accepted new pack gun. The core's class-wide OAR set (Haze Handgun Sprint, HazeClass_Pistol)
  // requires its absence, so a pack pistol's own Normal set wins. No pack ESP keyword is needed (added at load, like REPLACE).
  if(auto kw=d->LookupForm<RE::BGSKeyword>(0x354E,"Haze_Arsenal.esp")){if(!w->HasKeyword(kw))w->AddKeyword(kw);}
  else SKSE::log::warn("Gun pack: keyword HazeReplacedModel (Haze_Arsenal.esp 354E) missing - the core's class-wide OAR sets may cover {:08X}",w->GetFormID());
  // P2: exactly the pack's ammo class, perk class and (SHOP) tier keyword of each family - the plugin perk conditions
  // and the ammo checks read them. HazeClass_MachineGun / _Akimbo are left as the pack plugin authored them.
  const auto only=[&](unsigned first,unsigned n,unsigned keep){for(unsigned i=0;i<n;++i){auto k=d->LookupForm<RE::BGSKeyword>(first+i,"Haze_Arsenal.esp");if(!k)continue;
   if(i==keep){if(!w->HasKeyword(k))w->AddKeyword(k);}else if(w->HasKeyword(k))w->RemoveKeyword(k);}};
  only(hazeAmmo::keyword(0),hazeAmmo::count,g.ammo);only(kwClassFirst,6,g.perkClass);
  if(g.shop)only(hazePacks::tierKeywordFirst,3,g.shop->tier-1);
  if(g.baseSet)HAZE_DIAG_INFO("Gun pack base values: {:08X} '{}': {} (pack, over the GUN line)",w->GetFormID(),g.name,hazePack::baseSummary(g));
  HAZE_DIAG_INFO("Gun pack: {:08X} '{}' -> slot {} base {} perkClass {} ammo {} mode {}{}",w->GetFormID(),g.name,originals+k,variants[g.baseRow].name,
   hazePack::perkClassNames[g.perkClass],g.ammo,static_cast<int>(g.mode),g.lever?" (lever)":"");
 }
 SKSE::log::info("Weapon registry: originals={} keywordMismatches={} extras={} rejected={} capacity={} enchantBlockAddedAtLoad={} packGuns={} packRefused={} replaced={} replaceRefused={} replaceConflicts={}",originalSet.size(),mismatched,extraCount,rejected,extraCapacity,enchantBlocked,hazePacks::registered,hazePacks::refused,hazePacks::replaced,hazePacks::replaceRefused,hazePacks::replaceConflicts);
}
}
