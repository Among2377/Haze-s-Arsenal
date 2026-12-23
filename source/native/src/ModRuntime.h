#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "../../shared/HazeText.h"
#include "ModPolicy.h"
#include "AkimboPolicy.h"
#include "AkimboSave.h"
#include "ChamberPolicy.h"
#include "AmmoCatalog.h"
#include "PartInventoryPolicy.h"
#include "ModMagazine.h"
#include "ShotgunCatalog.h"
#include "InstanceClassPolicy.h"   // phase 3
#include "UpgradeKitPolicy.h"
#include "WeaponRegistry.h"
#include "CoreView.h"   // the folding sights of the core guns
#include <RE/Skyrim.h>
#include <atomic>
#include <fstream>
#include <memory>
#include <limits>
#include <map>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

// weapon modification and tier upgrade runtime (player only).
// Identity: one modified gun carries a hidden instance number in its own item data
// (ExtraCharge = markerBase + id). Haze guns cannot be enchanted, so the charge slot is
// otherwise unused; the item's data travels with it through containers, followers,
// merchants, the ground and saves (probe v0.6).
// The engine ExtraUniqueID is NOT used as a key (re-numbered per owner).
// Target of every change: the Haze gun in the player's right hand (choosing a gun in
// the UI equips it first), so the item always has its own ExtraDataList.
// Each instance owns its loaded rounds AND their ammo type. A change of parts or
// tier marks the instance for an empty magazine; the magazine owner logic in Plugin.cpp
// applies it whether the instance is held now or later.
// Thread: every entry point runs on the main thread (SKSE task / event / update).
namespace hazeModRuntime {
using namespace hazeMods;
inline constexpr std::uint32_t record=0x55464758;              // 'UFGX' (Plugin.cpp 'UFGM' = 0x5546474D)
inline constexpr std::uint32_t recordVersion=4;               // v2: + ammo type per instance; v4 (P5a-2): + FO4 look ids
inline constexpr float markerBase=1000000.f;
inline constexpr std::uint32_t maxInstances=100000;          // markerBase+id stays an exact float
inline Catalog catalog;
inline std::array<RE::TESObjectMISC*,maxParts> items{};
inline std::array<RE::TESObjectMISC*,maxParts> purchaseItems{};
// P5a: the slot kits, and the old part products (form, slot) kept only to be converted / rotated out.
inline std::array<RE::TESObjectMISC*,hazePartKits::catalog.size()> kitForms{};
// the kits registered packs name in MODSLOT lines that are not
// core kits (e.g. a pack rail attachment kit) - sold and priced like the core kits. Frozen at init.
inline std::vector<RE::TESObjectMISC*> packKitForms;
inline std::array<bool,hazePartKits::catalog.size()> kitSold{};   // the core kit is used by a core part or a pack position
inline std::vector<std::pair<RE::TESObjectMISC*,unsigned>> legacyParts;
inline std::array<RE::TESObjectMISC*,hazeUpgradeKits::catalog.size()> upgradeKits{};
inline std::recursive_mutex lock;

// P5a-2: looks[position] = index into the gun's hazePack::ModExt::looks (FO4-style pack guns), none = empty.
inline constexpr auto noLooks=[]{std::array<std::int16_t,hazePack::maxExtPositions> a{};a.fill(none);return a;}();
struct Instance{RE::FormID weapon=0;Loadout loadout;ufg::Magazine mag,leftMag;RE::FormID ammo=0;bool resetPending=false;std::array<std::int16_t,hazePack::maxExtPositions> looks=noLooks;
 std::vector<std::pair<std::string,std::string>> keptLooks;
 bool laserOn=false,flashOn=false;std::uint8_t selector=hazeAttach::unset;
 std::uint8_t folded=0;   // bit 1 bipod, 2 stock,: 4 sights - flipped from the default state (open or MODSTATEDEFAULT), see shownFold
 std::uint8_t reticle=0;   // scope overlay reticle, 0 = the MCM style, 1..6 = style + 1 (Y menu)
 bool altAim=false;        // the second sight (MODANCHOR altsight) is wanted (Y menu "조준 전환")
 std::array<std::int8_t,hazePack::maxExtPositions> kitSpent=[]{std::array<std::int8_t,hazePack::maxExtPositions> a{};a.fill(-1);return a;}();   // -1 unknown, 0 free, 1 paid
};   // (record 'HZAT')   // saved FO4 looks (position id, look id) the current pack does not offer - kept, not applied
inline std::unordered_map<std::uint32_t,Instance> instances;
// kits owed to the player - a refund that did not arrive. Paid at the next load / mod action, saved in 'HZKS'.
struct OwedKit{std::string plugin;std::uint32_t local=0;std::uint16_t count=0;};
inline std::vector<OwedKit> owedKits;
// the fold bits of an unmodified gun (no instance), per form - folding never creates an instance.
// a saved instance of a gun not registered this session - kept as read, written back, never applied.
struct Dormant{std::uint32_t id=0;RE::FormID weapon=0;std::uint8_t tier=0;std::vector<std::string> parts;std::int32_t loaded=0;
 std::uint32_t sequence=0,shots=0,flags=0;RE::FormID ammo=0;hazeAkimbo::SavedMagazine left{};std::vector<std::pair<std::string,std::string>> looks;
 bool hasAttach=false;std::uint8_t attach=0,selector=hazeAttach::unset;};
inline std::vector<Dormant> dormant;
// (review A L1): the HZKS kit rows of an instance whose pack is not loaded (dormant, or a REPLACE gun without its pack) -
// written back unchanged.
inline std::unordered_map<std::uint32_t,std::vector<std::pair<std::string,std::uint8_t>>> keptKits;
inline std::unordered_map<RE::FormID,std::uint8_t> formFolded;
inline std::unordered_map<RE::FormID,std::uint8_t> formSelectors;   // the selector of an unmodified gun (no instance), per form
inline constexpr std::uint32_t attachRecord=0x485A4154;            // 'HZAT' v1: laser / flashlight / selector per instance (and per form)
inline constexpr std::uint32_t kitRecord=0x485A4B53;               // 'HZKS' v1: kit spent per installed look
inline std::uint32_t nextId=1;
inline std::uint32_t equippedId=0;                             // cached by refresh()
inline float appliedSpeed=0;                                   // SpeedMult points currently added by mods
// the equipped gun's base SpeedMult points (form id -> UFGGunTuning column 13 / pack STAT), filled at
// the tuning load; MCM [EquipMove] bEnabled turns it off.
inline std::unordered_map<RE::FormID,float> equipMove;
inline std::atomic_bool equipMoveOn{true};
inline float equipMoveOf(const RE::TESForm* weapon){
 if(!weapon||!equipMoveOn.load(std::memory_order_relaxed))return 0.f;
 const auto it=equipMove.find(weapon->GetFormID());return it==equipMove.end()?0.f:it->second;
}
// Overflow allowance of a weapon's ledger (marksmanship perk), set by Plugin.cpp.
inline int(*overflowFor)(const RE::TESForm*)=nullptr;

// Published for the projectile launcher / hit path (read without the lock).
struct Active{RE::FormID weapon=0;std::uint32_t id=0;Modifiers mods;Loadout loadout;std::array<std::int16_t,hazePack::maxExtPositions> looks=noLooks;
 std::array<std::int16_t,hazePack::maxExtPositions> visual=noLooks;   // G07-RAIL-01: what the positions show (MODVARIANT applied)
 bool laser=false,flash=false;
 std::uint8_t folded=0;bool braced=false,bracable=false;
 std::uint8_t reticle=0;   // the held instance's reticle (0 = MCM)
 bool altWant=false,altAim=false;float altZoom=0.f;   // second sight wanted / applied (changes only while not aiming), its zoom
 RE::FormID probe=0;
 RE::FormID held=0;};   // the right-hand Haze weapon, instance or not (event stamps)   // an unmodified held gun with MODDEFAULT fold looks - mods = their state effects only   // fold bits; crouch_still effects on / possible   // the held instance's laser / flashlight are on   // looks: P5b
inline std::shared_ptr<const Active> published=std::make_shared<const Active>();
// written by the weapon tick - while the player aims, refresh() keeps the applied sight (switch from the next ADS).
inline std::atomic<bool> adsHeld{false};
// what the weapon model / OAR globals / IED show - an effects-only change (crouch_still brace) is not one.
inline bool sameLook(const Active* a,const Active* b){
 if(!a||!b)return a==b;
 return a->weapon==b->weapon&&a->id==b->id&&a->held==b->held&&a->probe==b->probe&&a->loadout==b->loadout&&a->looks==b->looks&&
  a->visual==b->visual&&a->laser==b->laser&&a->flash==b->flash&&a->folded==b->folded&&a->altAim==b->altAim;   // OAR sight value
}
// a graph event deferred to a main-thread task is stale when the session (load / new game), the held
// instance or the held weapon changed after it arrived.
inline std::atomic<std::uint32_t> epoch{0};
struct EventStamp{std::uint32_t epoch=0,id=0;RE::FormID held=0;bool operator==(const EventStamp&)const=default;};
inline EventStamp stamp(){const auto a=std::atomic_load(&published);return {epoch.load(),a?a->id:0u,a?a->held:0u};}
inline Modifiers activeFor(const RE::TESForm* weapon){
 const auto a=std::atomic_load(&published);
 return a&&weapon&&((a->id&&a->weapon==weapon->GetFormID())||(a->probe&&a->probe==weapon->GetFormID()))?a->mods:Modifiers{};
}

inline RE::PlayerCharacter* player(){return RE::PlayerCharacter::GetSingleton();}
inline std::uint32_t idOf(const RE::ExtraDataList* x){
 auto c=x?x->GetByType<RE::ExtraCharge>():nullptr;if(!c)return 0;
 const float v=c->charge-markerBase;
 if(!(v>=1.f)||v>static_cast<float>(maxInstances)||v!=std::floor(v))return 0;
 return static_cast<std::uint32_t>(v);
}
// a pack gun is modifiable only with MODS|base (its model fits the base gun's parts) and, with SHOP, the
// base gun's tier (the tier upgrade targets are the base gun's).
inline std::optional<std::size_t> rowOf(const RE::TESForm* weapon){
 auto s=hazeRegistry::slotOf(weapon);if(!s)return std::nullopt;const auto row=hazeRegistry::profileOfSlot(*s);
 if(hazePacks::isPack(*s)){
  const auto* g=hazePacks::gunOfSlot(*s);const bool ext=g&&g->ext.has_value();   // P5a-2: an extended gun always opens the window
  if(!hazePacks::baseMods(*s)&&!ext)return std::nullopt;
  const auto* shop=hazePacks::shop(*s);if(!ext&&!hazePacks::tiers(*s)&&shop&&catalog.baseTier[row]&&shop->tier!=catalog.baseTier[row])return std::nullopt;   // own TIER
 }
 return row;
}
// P5a-2: the FO4-style extended modification of a pack gun (MODSTYLE), else nullptr.
inline const hazePack::ModExt* extOf(const RE::TESForm* weapon){
 auto s=hazeRegistry::slotOf(weapon);const auto* g=s?hazePacks::modelOf(*s):nullptr;return g&&g->ext?&*g->ext:nullptr;   // REPLACE too
}
// Tier upgrade uses the base gun's targets: a pack gun only when its SHOP tier is the base gun's.
inline bool tierUpgradable(const RE::TESForm* weapon,std::size_t row){
 auto s=hazeRegistry::slotOf(weapon);if(!s||!hazePacks::isPack(*s))return true;
 if(hazePacks::tiers(*s))return true;   // its own targets - no tier match needed
 const auto* shop=hazePacks::shop(*s);return !shop||!catalog.baseTier[row]||shop->tier==catalog.baseTier[row];
}
// the tier table of `weapon` - a pack gun's own TIER lines (base tier = its SHOP tier, else its base
// gun's), else the catalog row.
inline hazeMods::TierView tiersOf(const RE::TESForm* weapon,std::size_t row){
 auto s=hazeRegistry::slotOf(weapon);
 if(s)if(const auto* t=hazePacks::tiers(*s)){const auto* shop=hazePacks::shop(*s);return {static_cast<std::uint8_t>(shop?shop->tier:row<hazeRegistry::originals?catalog.baseTier[row]:0),t};}
 return hazeMods::tierView(catalog,row);
}
// the absolute tier `weapon` is at with loadout l (0 = the gun's base tier) - MODTIERVALUE picks by it.
// R2: a pack gun without its own TIER whose SHOP tier is not its base gun's (it cannot be upgraded) = its SHOP tier.
inline std::uint8_t lookTier(const RE::TESForm* weapon,std::size_t row,const hazeMods::Loadout& l){
 if(const auto s=hazeRegistry::slotOf(weapon);s&&hazePacks::isPack(*s)&&!hazePacks::tiers(*s))if(const auto* shop=hazePacks::shop(*s);shop&&!tierUpgradable(weapon,row))return static_cast<std::uint8_t>(shop->tier);
 return hazeMods::currentTier(tiersOf(weapon,row),l);}
inline std::uint8_t lookTier(const RE::TESForm* weapon,const hazeMods::Loadout& l){const auto row=rowOf(weapon);return row?lookTier(weapon,*row,l):std::uint8_t{0};}
inline RE::TESObjectMISC* extKit(const hazePack::ExtPosition& p){
 auto d=RE::TESDataHandler::GetSingleton();return d?d->LookupForm<RE::TESObjectMISC>(p.kitLocal,p.kitPlugin):nullptr;
}
// The gun values of `weapon` (a pack gun: its pack row) and its 0.99.9 chamber rounds (a pack gun: its CHAMBER).
inline const Variant& gunRow(const RE::TESForm* weapon,std::size_t row){auto s=hazeRegistry::slotOf(weapon);if(s)if(auto p=hazePacks::row(*s))return *p;return variants[row];}
// R10: the gun's shotgun table (pack SHOTGUN line first).
inline const hazeShotgun::ShotgunSpec* shotgunOfGun(const RE::TESForm* weapon,std::size_t row){auto s=hazeRegistry::slotOf(weapon);return s?hazePacks::shotgunOf(*s,variants[row].id):hazeShotgun::specification(variants[row].id);}
inline unsigned chamberOf(const RE::TESForm* weapon,std::size_t row){auto s=hazeRegistry::slotOf(weapon);if(s)if(auto t=hazePacks::chamberOf(*s))return static_cast<unsigned>(t->rounds);return hazeChamber::rounds(variants[row].id);}
// The worn (right hand) item data of `weapon` in the player's inventory.
inline RE::ExtraDataList* wornList(RE::TESObjectWEAP* weapon){
 auto p=player();auto inv=p?p->GetInventoryChanges():nullptr;
 if(!inv||!inv->entryList||!weapon)return nullptr;
 for(auto e:*inv->entryList)if(e&&e->object==weapon&&e->extraLists)
  for(auto x:*e->extraLists)if(x&&x->HasType(RE::ExtraDataType::kWorn))return x;
 return nullptr;
}
inline RE::TESObjectWEAP* rightHandHaze(){
 auto p=player();auto w=p?p->GetEquippedObject(false):nullptr;
 auto weapon=w?w->As<RE::TESObjectWEAP>():nullptr;
 return weapon&&rowOf(weapon)?weapon:nullptr;
}
inline Instance* find(std::uint32_t id){auto it=instances.find(id);return it==instances.end()?nullptr:&it->second;}
// Follow-up 3: the held instance as it is (current) and with one hypothetical change (after) - the mod
// window's option under the cursor. "<part id>" | "ext:<position>:<look>" | "ext:<position>:-" (the default). Never writes.
struct Preview{Modifiers current,after;std::string label;bool look=false;};   // look = the appearance changes
// does the core part set change which visual rules of the gun apply (set by hazeWeaponVisuals::init)?
inline bool(*corePartsLookDiffer)(const RE::TESForm*,const std::vector<std::string>&,const std::vector<std::string>&)=nullptr;
// a pack gun's shown fold bits for stored ones (and back: the same flip) - MODSTATEDEFAULT.
inline std::uint8_t packFold(const hazePack::ModExt* e,const std::array<std::int16_t,hazePack::maxExtPositions>& looks,std::uint8_t bits){
 return e?static_cast<std::uint8_t>(bits^hazePack::defaultFolds(*e,looks)):bits;
}
// after a look change of an instance.
inline void followFold(const hazePack::ModExt& e,Instance& in,const std::array<std::int16_t,hazePack::maxExtPositions>& before){
 in.folded=static_cast<std::uint8_t>(hazePack::foldsAfter(e,before,in.looks,in.folded));
}
inline Modifiers modifiersOf(const Instance& in,bool withBrace=true);   // false = without the crouch_still brace
inline std::optional<Preview> preview(const RE::TESForm* weapon,std::string_view request){
 std::scoped_lock guard(lock);
 if(!weapon||!catalog.valid()||!rowOf(weapon))return std::nullopt;
 Instance in{};in.weapon=weapon->GetFormID();
 bool heldFound=false;
 if(const auto a=std::atomic_load(&published);a&&a->id&&a->weapon==in.weapon)if(const auto* held=find(a->id)){in=*held;heldFound=true;}
 if(!heldFound)if(const auto it=formFolded.find(in.weapon);it!=formFolded.end())in.folded=it->second;   // (review A L2): the form fold state
 const auto* ext=extOf(weapon);const bool defaults=ext&&(hazePack::defaultEffects(*ext)||hazePack::defaultFolds(*ext,noLooks));   // MODDEFAULT effects
 Preview out;out.current=in.loadout.count()||in.looks!=noLooks||in.folded||defaults?modifiersOf(in,false):Modifiers{};   // no brace   // folded
 const Instance before=in;
 if(request.rfind("ext:",0)==0){
  const auto* e=extOf(weapon);if(!e)return std::nullopt;
  const auto rest=request.substr(4);const auto c=rest.find(':');if(c==std::string_view::npos)return std::nullopt;
  std::size_t position=0,look=0;
  try{position=std::stoul(std::string(rest.substr(0,c)));}catch(...){return std::nullopt;}
  if(position>=e->positions.size())return std::nullopt;
  const auto what=rest.substr(c+1);
  if(what=="-"){in.looks[position]=none;out.label=e->positions[position].name+HZT(" 기본");}
  else{
   try{look=std::stoul(std::string(what));}catch(...){return std::nullopt;}
   if(look>=e->looks.size()||e->looks[look].list!=e->positions[position].list)return std::nullopt;
   out.label=e->looks[look].name;
   if(hazePack::defaultAlias(*e,position,look))in.looks[position]=none;
   else{in.looks[position]=static_cast<std::int16_t>(look);
    for(const int b:e->looks[look].blocks)if(b>=0&&static_cast<std::size_t>(b)<in.looks.size())in.looks[static_cast<std::size_t>(b)]=none;}   // MODBLOCK
  }
  followFold(*e,in,before.looks);
 }else{
  const auto index=catalog.find(request);if(!index)return std::nullopt;
  in.loadout.parts[static_cast<std::size_t>(catalog.parts[*index].slot)]=static_cast<std::int16_t>(*index);out.label=catalog.parts[*index].name;
 }
 out.after=in.loadout.count()||in.looks!=noLooks||in.folded||defaults?modifiersOf(in,false):Modifiers{};
 // the appearance - FO4 looks by what the positions show, core parts by the gun's visual rules
 if(const auto* e=extOf(weapon))out.look=hazePack::visualLooks(*e,before.looks)!=hazePack::visualLooks(*e,in.looks);   // = visualOf (defined below)
 if(!out.look&&corePartsLookDiffer&&before.loadout.parts!=in.loadout.parts)if(const auto row=rowOf(weapon)){
  auto ids=[&](const Loadout& l){std::vector<std::string> v;for(auto i:hazeMods::effective(catalog,l,*row).parts)if(i!=hazeMods::none)v.push_back(catalog.parts[static_cast<std::size_t>(i)].id);return v;};
  out.look=corePartsLookDiffer(weapon,ids(before.loadout),ids(in.loadout));
 }
 return out;
}
// G07-RAIL-01: what a gun's positions show for these installed looks (MODVARIANT).
inline std::array<std::int16_t,hazePack::maxExtPositions> visualOf(const RE::TESForm* weapon,const std::array<std::int16_t,hazePack::maxExtPositions>& looks){
 const auto* e=extOf(weapon);return e?hazePack::visualLooks(*e,looks):looks;
}
// an installed look of the instance is a laser / a flashlight.
inline bool lookHas(const RE::TESForm* weapon,const Instance& in,bool laser){
 const auto* e=extOf(weapon);if(!e)return false;
 for(std::size_t p=0;p<e->positions.size()&&p<in.looks.size();++p){const auto li=in.looks[p];
  if(li>=0&&static_cast<std::size_t>(li)<e->looks.size()&&(laser?e->looks[static_cast<std::size_t>(li)].laser:e->looks[static_cast<std::size_t>(li)].flashlight.has_value()))return true;}
 return false;
}
// an installed look of the instance has an open-fold state of this kind (0 bipod, 1 stock).
inline bool foldHas(const RE::TESForm* weapon,const Instance& in,unsigned kind){
 if(kind==hazePack::foldSight)if(const auto* v=hazeCoreView::of(weapon))return v->fold.has_value();
 const auto* e=extOf(weapon);if(!e)return false;
 for(std::size_t p=0;p<e->positions.size();++p){const int li=hazePack::foldLookAt(*e,in.looks,p);   // installed, else MODDEFAULT (Uzi)
  if(li>=0&&e->looks[static_cast<std::size_t>(li)].fold&&e->looks[static_cast<std::size_t>(li)].fold->kind==kind)return true;}
 return false;
}
// crouched + not moving + gun drawn for a short while (set by the player update); crouch_still effects.
inline std::atomic<bool> braced{false};
// The first look of each kind (position order) in its current state has crouch_still / not_crouch_still effects - only
// then braced matters.
inline bool bracable(const RE::TESForm* weapon,const Instance& in){
 const auto* e=extOf(weapon);if(!e)return false;unsigned used=0;const auto shown=packFold(e,in.looks,in.folded);
 for(std::size_t p=0;p<e->positions.size();++p){const int li=hazePack::foldLookAt(*e,in.looks,p);if(li<0)continue;
  const auto& f=e->looks[static_cast<std::size_t>(li)].fold;if(!f||(used&(1u<<f->kind)))continue;used|=1u<<f->kind;
  const bool folded=((shown>>f->kind)&1u)!=0;
  for(const auto& x:f->effects)if((x.crouchStill||x.notCrouchStill)&&x.folded==folded)return true;}
 return false;
}
// Invalid table (missing / wrong version): every saved modification and tier is inert.
inline Modifiers modifiersOf(const Instance& in,bool withBrace){
 if(!catalog.valid())return {};
 auto weapon=RE::TESForm::LookupByID(in.weapon);auto row=rowOf(weapon);
 if(!row)return {};
 auto m=combine(catalog,effective(catalog,in.loadout,*row));
 if(!m)return {};
 if(const auto* e=extOf(weapon)){   // P5a-2: installed looks
  for(std::size_t p=0;p<e->positions.size()&&p<in.looks.size();++p)if(in.looks[p]>=0&&static_cast<std::size_t>(in.looks[p])<e->looks.size())++m->modCount;
  // a laser-kind look only while on (the first installed one); one flashlight, on or
  // off. (FB): then the MODDEFAULT looks of the positions in the default state (hazePack::effectLooks).
  // a laser look that is off (or a second one) still gives its move_speed.
  const auto tier=lookTier(weapon,*row,in.loadout);   // MODTIERVALUE; R2
  for(const auto& x:hazePack::effectLooks(*e,in.looks,in.laserOn)){const auto eff=hazePack::lookEffects(*e,x,tier);
   if(x.installed){if(!addEffects(*m,eff))return {};continue;}
   // (review A L3): a default look whose fixed value clashes with an installed look is skipped, not the whole gun.
   auto t=*m;if(addEffects(t,eff))*m=t;
   else{static unsigned clash=0;if(clash<8){++clash;SKSE::log::warn("Haze pack default look {} skipped: a fixed value clashes with an installed look",e->looks[static_cast<std::size_t>(x.look)].id);}}}
 }
 if(const auto* e=extOf(weapon)){const auto add=hazePack::foldStateEffects(*e,in.looks,packFold(e,in.looks,in.folded),withBrace&&braced.load());   // one bipod / one stock (installed, else MODDEFAULT)
  if(!add.empty()&&!addEffects(*m,add))return {};}
 resolveClassZoom(*m,*row);
 applyTier(tiersOf(weapon,*row),in.loadout,*m);   // pack TIER
 return *m;
}
// an unmodified pack gun's (form magazine) capacity - its MODDEFAULT looks' effects on the table capacity.
inline int formCapacity(const RE::TESForm* weapon,int base){
 const auto* e=extOf(weapon);if(!e||!hazePack::defaultEffects(*e))return base;
 Modifiers m{};for(const auto& x:hazePack::effectLooks(*e,noLooks,false))if(!addEffects(m,hazePack::lookEffects(*e,x)))return base;
 return hazeMods::capacity(base,m);
}
inline int capacityFor(std::uint32_t id,int base){
 auto in=find(id);if(!in)return base;
 return hazeMods::capacity(base,modifiersOf(*in));
}
inline ufg::Magazine& magazine(std::uint32_t id){return instances[id].mag;}
inline ufg::Magazine& leftMagazine(std::uint32_t id){return instances[id].leftMag;}
// Ammo type of an instance's reservation. Zero means no proven material.
inline RE::FormID ammo(std::uint32_t id){auto in=find(id);return in?in->ammo:0;}
// Consume the pending empty-magazine mark of an instance.
inline bool resetPending(std::uint32_t id){auto in=find(id);return in&&in->resetPending;}
inline bool takeReset(std::uint32_t id){auto in=find(id);if(!in||!in->resetPending)return false;in->resetPending=false;return true;}
inline void markReset(Instance& in){in.leftMag.restore(0,in.leftMag.sequence,in.leftMag.shots,in.leftMag.fault);in.mag.loaded=0;in.mag.needsCycle=in.mag.cycleBlocked=in.mag.afterLoadOwed=false;in.resetPending=true;}

// ---- names ------------------------------------------------------------------
// [Mod N] = Haze part slots + installed FO4 looks (finish looks not counted).
// the name itself (the item rename and the Y wheel use the same rule).
inline std::string currentName(const RE::TESObjectWEAP* weapon,const Instance& in){
 if(!weapon)return {};
 const auto row=rowOf(weapon);const auto& l=in.loadout;
 const auto* e=extOf(weapon);const std::size_t mods=l.count()+(e?hazePack::lookCount(*e,in.looks):0);
 // an installed look's MODGUNNAME replaces the gun name part (e.g. "Haze* Glock 18C (T2) [Mod 2]")
 const std::string base=e?hazePack::withGunName(weapon->GetName()?weapon->GetName():"",hazePack::lookGunName(*e,in.looks)):std::string(weapon->GetName()?weapon->GetName():"");
 auto name=displayName(base,mods,row?tiersOf(weapon,*row).base:0,l.tier);
 // R4: a class-changed instance names its class, e.g. "Haze* SCAR-H (T3) [Mod 2] [AR]".
 if(const auto c=modifiersOf(in).cls;row&&c&&*c<hazeInstance::classCount){
  const auto s=hazeRegistry::slotOf(weapon);const unsigned own=s?hazePacks::classOf(*s,gunRow(weapon,*row).cal):gunRow(weapon,*row).cal;
  // [AR] [SMG] [HG] [DMR] [SR] [SG], both editions.
  if(*c!=own){static constexpr const char* tags[]{"AR","SMG","HG","DMR","SR","SG"};name+=std::string(" [")+tags[*c]+"]";}
 }
 return name;
}
inline void rename(RE::ExtraDataList* x,const RE::TESObjectWEAP* weapon,const Instance& in){
 if(!x||!weapon)return;
 const auto name=currentName(weapon,in);
 if(auto t=x->GetByType<RE::ExtraTextDisplayData>())t->SetName(name.c_str());
 else x->Add(new RE::ExtraTextDisplayData(name.c_str()));
}
// the instance ids in the player's inventory (session-start conversions touch only these).
inline std::unordered_set<std::uint32_t> carriedIds(){
 std::unordered_set<std::uint32_t> out;auto p=player();auto inv=p?p->GetInventoryChanges():nullptr;
 if(!inv||!inv->entryList)return out;
 for(auto e:*inv->entryList){if(!e||!e->extraLists)continue;for(auto x:*e->extraLists)if(const auto id=idOf(x))out.insert(id);}
 return out;
}
// After load: rebuild the name of every modified gun the player carries, so a later
// base-name change never leaves a stale custom name.
inline void refreshNames(){
 auto p=player();auto inv=p?p->GetInventoryChanges():nullptr;
 if(!inv||!inv->entryList)return;
 for(auto e:*inv->entryList){
  auto weapon=e&&e->object?e->object->As<RE::TESObjectWEAP>():nullptr;
  if(!weapon||!rowOf(weapon)||!e->extraLists)continue;
  for(auto x:*e->extraLists)if(auto in=find(idOf(x)))rename(x,weapon,*in);
 }
}

// ---- published state --------------------------------------------------------
// the stored sight bit of a core gun means "flipped from its default" - up without a sight part, folded with one.
// The published bits are the shown state.
// a pack gun - flipped from its looks' MODSTATEDEFAULT.
inline std::uint8_t shownFold(const RE::TESForm* weapon,const Loadout& loadout,const std::array<std::int16_t,hazePack::maxExtPositions>& looks,std::uint8_t bits){
 if(const auto* e=extOf(weapon))return packFold(e,looks,bits);
 const auto* v=hazeCoreView::of(weapon);if(!v||!v->fold||!catalog.valid())return bits;
 const auto row=rowOf(weapon);if(!row)return bits;
 std::vector<std::string> ids;for(auto i:hazeMods::effective(catalog,loadout,*row).parts)if(i!=hazeMods::none)ids.push_back(catalog.parts[static_cast<std::size_t>(i)].id);
 return hazeCoreView::optic(*v,ids)?static_cast<std::uint8_t>(bits^(1u<<hazePack::foldSight)):bits;
}
// Recompute which instance is in the right hand and what it does. Call after equip
// changes, part/tier changes and load.
inline std::uint32_t refresh(){
 std::scoped_lock guard(lock);
 auto weapon=rightHandHaze();
 const auto id=weapon?idOf(wornList(weapon)):0;
 auto in=find(id);
 equippedId=in&&in->weapon==(weapon?weapon->GetFormID():0)?id:0;
 const auto form=equippedId?weapon->GetFormID():0;
 const auto loadout=equippedId?in->loadout:Loadout{};
 const auto looks=equippedId?in->looks:noLooks;   // P5b (also fixes P5a-2: a look change alone republishes)
 if(equippedId){   // a removed laser / flashlight look drops its on state
  if(in->laserOn&&!lookHas(weapon,*in,true))in->laserOn=false;
  if(in->flashOn&&!lookHas(weapon,*in,false))in->flashOn=false;
  for(unsigned k=0;k<hazePack::foldKinds;++k)if(((in->folded>>k)&1u)&&!foldHas(weapon,*in,k))in->folded&=static_cast<std::uint8_t>(~(1u<<k));   // back to open
 }
 const bool laser=equippedId&&in->laserOn,flash=equippedId&&in->flashOn;
 // the second sight - wanted while a shown look has one; applied = wanted, except while aiming (kept from before)
 const auto shownLooks=equippedId?visualOf(weapon,looks):noLooks;const auto* ext=equippedId?extOf(weapon):nullptr;
 const auto* alt=ext?hazePack::altLook(*ext,hazePack::sightLooks(ext,shownLooks,packFold(ext,looks,in->folded))):nullptr;   // folded sights give none
 if(equippedId&&in->altAim&&!alt)in->altAim=false;   // the look is gone: back to its main sight
 const bool altWant=equippedId&&in->altAim;
 // no instance - the form's fold bits; a gun whose MODDEFAULT looks fold publishes their state effects.
 Instance probeIn{};
 if(!equippedId&&weapon){probeIn.weapon=weapon->GetFormID();if(const auto it=formFolded.find(probeIn.weapon);it!=formFolded.end())probeIn.folded=it->second;}
 const auto* probeExt=!equippedId&&weapon?extOf(weapon):nullptr;   // or MODDEFAULT looks with effects
 const RE::FormID probe=!equippedId&&weapon&&(foldHas(weapon,probeIn,0)||foldHas(weapon,probeIn,1)||foldHas(weapon,probeIn,hazePack::foldSight)||(probeExt&&hazePack::defaultEffects(*probeExt)))?probeIn.weapon:0;
 const std::uint8_t folded=shownFold(weapon,loadout,looks,equippedId?in->folded:probe?probeIn.folded:std::uint8_t{0});const bool br=braced.load();   //
 // Equip tasks (including ammo events) and weapon sync can observe the same
 // owner. Preserve its visual snapshot identity unless the effective source
 // changed; otherwise each observation schedules a redundant root traversal.
 // The part catalog is initialized at DataLoaded and immutable in a session.
 const auto previous=std::atomic_load(&published);
 const bool altApplied=alt&&(adsHeld.load()&&previous&&equippedId&&previous->id==equippedId?previous->altAim:altWant);
 if(previous&&previous->weapon==form&&previous->id==equippedId&&previous->loadout==loadout&&previous->looks==looks&&previous->laser==laser&&previous->flash==flash&&previous->folded==folded&&previous->braced==br&&previous->reticle==(equippedId?in->reticle:std::uint8_t{0})&&previous->altWant==altWant&&previous->altAim==altApplied&&previous->probe==probe&&previous->held==(weapon?weapon->GetFormID():0u))return equippedId;
 auto next=std::make_shared<Active>();
 if(equippedId){next->weapon=form;next->id=equippedId;next->mods=modifiersOf(*in);next->loadout=loadout;next->looks=looks;next->visual=visualOf(weapon,looks);next->laser=laser;next->flash=flash;
  next->folded=folded;next->braced=br;next->bracable=bracable(weapon,*in);next->reticle=in->reticle;
  next->altWant=altWant;next->altAim=altApplied;next->altZoom=altApplied?alt->alt->zoom:0.f;}
 else if(probe){next->probe=probe;next->folded=folded;next->braced=br;next->bracable=bracable(weapon,probeIn);
  const auto* e=extOf(weapon);const auto add=e?hazePack::foldStateEffects(*e,probeIn.looks,folded,br):std::vector<hazeMods::Effect>{};
  Modifiers m{};bool ok=add.empty()||addEffects(m,add);
  const auto tier=e?lookTier(weapon,hazeMods::Loadout{}):std::uint8_t{0};   // an unowned gun is at its base tier
  if(e)for(const auto& x:hazePack::effectLooks(*e,probeIn.looks,false))ok=ok&&addEffects(m,hazePack::lookEffects(*e,x,tier));
  if(ok&&e){if(const auto row=rowOf(weapon))resolveClassZoom(m,*row);next->mods=m;}}   // a core gun (no pack data) keeps its plain values
 next->held=weapon?weapon->GetFormID():0u;
 std::atomic_store(&published,std::shared_ptr<const Active>(std::move(next)));
 return equippedId;
}
inline std::uint32_t equippedInstance(){return equippedId;}
// S2: toggle the held instance's laser (true) or flashlight; nullopt = not installed. Republishes.
inline std::optional<bool> toggleAttachment(bool laser){
 std::scoped_lock guard(lock);
 auto in=find(equippedId);auto weapon=in?RE::TESForm::LookupByID(in->weapon):nullptr;
 if(!in||!lookHas(weapon,*in,laser))return std::nullopt;
 auto& v=laser?in->laserOn:in->flashOn;v=!v;
 HAZE_DIAG_INFO("Haze {} {} (instance {})",laser?"laser":"flashlight",v?"on":"off",equippedId);
 refresh();return v;
}
// open / fold the held gun's bipod (0) or stock (1): `folded` nullopt = toggle. nullopt result = no such look
// (installed or MODDEFAULT); else true = open. an unmodified gun keeps its state per form - no instance is created,
// so its magazine owner, rounds and selector stay as they are; a later first part copies the form state into the instance.
inline std::optional<bool> setFold(unsigned kind,std::optional<bool> folded){
 std::scoped_lock guard(lock);
 auto weapon=rightHandHaze();if(kind>=hazePack::foldKinds||!weapon)return std::nullopt;
 auto in=find(equippedId);if(in&&in->weapon!=weapon->GetFormID())in=nullptr;
 Instance probe{};probe.weapon=weapon->GetFormID();
 if(!in)if(const auto it=formFolded.find(probe.weapon);it!=formFolded.end())probe.folded=it->second;
 if(!foldHas(weapon,in?*in:probe,kind))return std::nullopt;
 auto& bits=in?in->folded:probe.folded;
 const bool was=((shownFold(weapon,in?in->loadout:Loadout{},in?in->looks:noLooks,bits)>>kind)&1u)!=0,want=folded?*folded:!was;   // the shown state
 if(want==was)return !want;
 bits^=static_cast<std::uint8_t>(1u<<kind);
 if(!in){if(probe.folded)formFolded[probe.weapon]=probe.folded;else formFolded.erase(probe.weapon);}
 HAZE_DIAG_INFO("Haze {} {}{}{}",kind==hazePack::foldSight?"sights":kind?"stock":"bipod",want?"folded":"open",folded?" (clip)":"",in?"":" (form)");
 refresh();return !want;
}
inline std::optional<bool> toggleFold(unsigned kind){return setFold(kind,std::nullopt);}
// the held instance's scope reticle, 01 -> 06 -> 01, starting after the shown one (MCM style while 0).
// Only an instance whose parts give the scope overlay; nullopt = no such instance. Result = the new style 0..5.
// the held instance's sight - the look's own <-> its second sight (MODANCHOR altsight).
// Applied from the next ADS (refresh keeps the applied one while aiming). nullopt = no such look; else true = second sight wanted.
inline std::optional<bool> toggleAim(){
 std::scoped_lock guard(lock);
 auto weapon=rightHandHaze();auto in=find(equippedId);if(!weapon||!in||in->weapon!=weapon->GetFormID())return std::nullopt;
 const auto* e=extOf(weapon);if(!e||!hazePack::altLook(*e,hazePack::sightLooks(e,visualOf(weapon,in->looks),packFold(e,in->looks,in->folded))))return std::nullopt;
 in->altAim=!in->altAim;
 HAZE_DIAG_INFO("Haze aim switch: {} sight (instance {}){}",in->altAim?"second":"main",equippedId,adsHeld.load()?" - from the next ADS":"");
 refresh();return in->altAim;
}
// the scope overlay of the held gun - its parts give one and the applied sight is not a second sight (see-through).
inline bool overlayFor(const RE::TESForm* weapon){
 if(const auto* v=hazeCoreView::of(weapon);v&&v->scope)return true;   // V6: the VSS comes with its scope
 const auto a=std::atomic_load(&published);
 return activeFor(weapon).sniperScope&&!(weapon&&a&&a->altAim&&a->id&&a->weapon==weapon->GetFormID());
}
// the applied second sight's zoom of the held gun (0 = none).
inline float altZoomFor(const RE::TESForm* weapon){
 const auto a=std::atomic_load(&published);
 return weapon&&a&&a->altAim&&a->id&&a->weapon==weapon->GetFormID()?a->altZoom:0.f;
}
inline std::optional<unsigned> cycleReticle(unsigned mcmStyle,unsigned count){
 std::scoped_lock guard(lock);
 auto weapon=rightHandHaze();auto in=find(equippedId);if(!weapon||!in||in->weapon!=weapon->GetFormID()||!count)return std::nullopt;
 if(!modifiersOf(*in).sniperScope)return std::nullopt;
 const unsigned shown=in->reticle&&in->reticle<=count?in->reticle-1u:std::min(mcmStyle,count-1),next=(shown+1)%count;
 in->reticle=static_cast<std::uint8_t>(next+1);
 HAZE_DIAG_INFO("Haze scope reticle {:02} (instance {})",next+1,equippedId);
 refresh();return next;
}
// (Uzi): graph annotation "HazeFoldOpen.<bipod|stock>" /
// "HazeFoldClose.<kind>" (tag lower-cased by the sink; or the bare tag with payload <kind>) from the player's clips.
inline void foldEvent(std::string_view tag,std::string_view payload){
 bool open=false;std::string_view rest;
 if(tag.starts_with("hazefoldopen")){open=true;rest=tag.substr(12);}else if(tag.starts_with("hazefoldclose"))rest=tag.substr(13);else return;
 std::string kind(rest.empty()?payload:rest.front()=='.'?rest.substr(1):std::string_view{});
 for(auto& c:kind)c=static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
 if(kind=="bipod")setFold(0,!open);else if(kind=="stock")setFold(1,!open);else if(kind=="sight")setFold(hazePack::foldSight,!open);
}
// the stored selector state of a gun (its instance, else its form); unset = never changed.
inline std::uint8_t storedSelector(const RE::TESForm* weapon,std::uint32_t id){
 std::scoped_lock guard(lock);if(!weapon)return hazeAttach::unset;
 if(auto in=find(id);in&&in->weapon==weapon->GetFormID())return in->selector;
 const auto it=formSelectors.find(weapon->GetFormID());return it==formSelectors.end()?hazeAttach::unset:it->second;
}
inline void storeSelector(const RE::TESForm* weapon,std::uint32_t id,std::uint8_t v){
 std::scoped_lock guard(lock);if(!weapon)return;
 if(auto in=find(id);in&&in->weapon==weapon->GetFormID()){in->selector=v;return;}
 formSelectors[weapon->GetFormID()]=v;
}

// Movement: player SpeedMult +/- percent points while the modified gun is equipped
// plus the ADS movement field while aiming.
// plus the equipped gun's own base change (every Haze / pack gun, modified or not).
inline void updateSpeed(bool aiming){
 auto p=player();if(!p)return;
 const auto a=std::atomic_load(&published);
 float want=0;
 {auto w=p->GetEquippedObject(false);want=equipMoveOf(w?w->As<RE::TESObjectWEAP>():nullptr);}
 auto held=rightHandHaze();
 if(a&&held&&((a->id&&held->GetFormID()==a->weapon)||(a->probe&&held->GetFormID()==a->probe))){   // probe too
  want+=a->mods.percent[static_cast<std::size_t>(Field::moveSpeed)];
  if(aiming)want+=a->mods.percent[static_cast<std::size_t>(Field::adsMoveSpeed)];
 }
 if(!std::isfinite(want))want=0;
 want=std::clamp(want,-90.f,200.f);
 if(std::fabs(want-appliedSpeed)<0.001f)return;
 auto av=p->AsActorValueOwner();
 av->ModActorValue(RE::ACTOR_VALUE_MODIFIERS::kTemporary,RE::ActorValue::kSpeedMult,want-appliedSpeed);
 // SpeedMult changes take effect on the next movement recompute; nudging carry
 // weight forces it immediately (net zero).
 av->ModActorValue(RE::ACTOR_VALUE_MODIFIERS::kTemporary,RE::ActorValue::kCarryWeight,0.1f);
 av->ModActorValue(RE::ACTOR_VALUE_MODIFIERS::kTemporary,RE::ActorValue::kCarryWeight,-0.1f);
 appliedSpeed=want;
}

// ---- items --------------------------------------------------------------------------
inline int count(RE::TESBoundObject* item){
 auto p=player();auto inv=p?p->GetInventoryChanges():nullptr;
 if(!item||!inv)return 0;
 return std::max(0,inv->GetCount(item,[](const RE::InventoryEntryData*){return true;}));
}
// give one item and see it arrive; false = not seen (the caller keeps the part / look for a retry).
inline bool giveSeen(RE::TESBoundObject* item){
 auto p=player();if(!item||!p)return false;
 const auto before=count(item);p->AddObjectToContainer(item,nullptr,1,nullptr);return count(item)>=before+1;
}
// refund one kit of position `pos`; one that does not arrive is owed (never lost, never given twice).
inline bool refundKit(const hazePack::ExtPosition& pos){
 auto kit=extKit(pos);if(kit&&giveSeen(kit))return true;
 for(auto& o:owedKits)if(o.plugin==pos.kitPlugin&&o.local==pos.kitLocal){if(o.count<1000)++o.count;return false;}
 if(owedKits.size()<256&&pos.kitLocal)owedKits.push_back({pos.kitPlugin,pos.kitLocal,1});
 return false;
}
inline void payOwedKits(const char* why){
 std::scoped_lock guard(lock);
 if(owedKits.empty())return;
 auto d=RE::TESDataHandler::GetSingleton();unsigned paid=0,left=0;
 for(auto& o:owedKits){auto kit=d?d->LookupForm<RE::TESObjectMISC>(o.local,o.plugin):nullptr;
  while(o.count&&kit&&giveSeen(kit)){--o.count;++paid;}
  left+=o.count;}
 std::erase_if(owedKits,[](const OwedKit& o){return o.count==0;});
 SKSE::log::info("Owed kits: {} returned, {} still owed ({})",paid,left,why);
}
inline RE::TESObjectMISC* purchaseItem(std::size_t index){return index<catalog.parts.size()?purchaseItems[index]:nullptr;}
inline std::string_view partName(std::size_t index){
 if(index>=catalog.parts.size())return {};
 const auto name=hazePartItems::sharedName(catalog.parts[index].item);
 // a shared physical name is translated at output; catalog names come from the installed language's HazeWeaponMods.txt.
 return name.empty()?std::string_view(catalog.parts[index].name):std::string_view(HZT(name.data()));
}
inline std::vector<RE::TESObjectMISC*> familyItems(std::size_t index){
 std::vector<RE::TESObjectMISC*> out;
 if(index<catalog.parts.size()&&purchaseItems[index])out.push_back(purchaseItems[index]);   // P5a: the slot kit
 return out;
}
inline int partCount(std::size_t index){
 std::int64_t total=0;for(auto item:familyItems(index))total+=count(item);
 return static_cast<int>(std::min<std::int64_t>(total,std::numeric_limits<int>::max()));
}
inline RE::TESObjectMISC* availablePartItem(std::size_t index){
 for(auto item:familyItems(index))if(count(item)>0)return item;
 return nullptr;
}
// Merchant operations need every canonical product; missing physical items must
// not silently rotate only part of the player's sold stock.
inline std::vector<RE::TESObjectMISC*> allPartItems(){
 std::scoped_lock guard(lock);std::vector<RE::TESObjectMISC*> out;
 if(!catalog.valid()||catalog.parts.empty())return out;
 for(std::size_t i=0;i<catalog.parts.size();++i){
  // Items of other plugins (test parts) are never stocked; a missing one must not block the shop.
  if(!catalog.parts[i].itemPlugin.empty())continue;
  if(!items[i]||!purchaseItems[i])return {};
  for(auto item:{items[i],purchaseItems[i]})if(std::find(out.begin(),out.end(),item)==out.end())out.push_back(item);
 }
 for(auto kit:kitForms)if(kit&&std::find(out.begin(),out.end(),kit)==out.end())out.push_back(kit);   // kits no Haze part uses (paint)
 for(const auto& [item,slot]:legacyParts)if(std::find(out.begin(),out.end(),item)==out.end())out.push_back(item);   // P5a: old stock rotates out
 for(auto kit:packKitForms)if(kit&&std::find(out.begin(),out.end(),kit)==out.end())out.push_back(kit);   // pack kits
 return out;
}
inline std::vector<RE::TESObjectMISC*> saleProducts(){
 std::scoped_lock guard(lock);std::vector<RE::TESObjectMISC*> out;
 if(allPartItems().empty())return out;
 for(std::size_t i=0;i<catalog.parts.size();++i){
  const auto& part=catalog.parts[i];auto item=purchaseItems[i];
  if(part.usable&&part.itemPlugin.empty()&&item&&std::find(out.begin(),out.end(),item)==out.end())out.push_back(item);   // P5a: the slot kits
 }
 for(std::size_t k=0;k<kitForms.size();++k)if(const auto kit=kitForms[k];kit&&kitSold[k]&&std::find(out.begin(),out.end(),kit)==out.end())out.push_back(kit);   // used kits only (paint / receiver: packs)
 for(auto kit:packKitForms)if(kit&&std::find(out.begin(),out.end(),kit)==out.end())out.push_back(kit);   // pack kits (one each)
 return out;
}

// ---- install / swap / remove / upgrade (UI) -------------------------------------------
struct Result{Refusal refusal=Refusal::none;const char* reason=nullptr;};
// The instance of the held gun, created (with its hidden number) when `create`.
inline Instance* heldInstance(RE::TESObjectWEAP* weapon,RE::ExtraDataList* x,bool create,const char*& why){
 auto id=idOf(x);auto in=find(id);
 if(in&&in->weapon==weapon->GetFormID())return in;
 if(!create)return nullptr;
 if(instances.size()>=maxInstances||nextId>maxInstances){why=HZT("개조 총기 수가 너무 많습니다");return nullptr;}
 id=nextId++;in=&instances[id];in->weapon=weapon->GetFormID();
 // the unmodified gun's fold bits and fire mode carry over to its first instance.
 if(const auto f=formFolded.find(in->weapon);f!=formFolded.end())in->folded=f->second;
 if(const auto sel=formSelectors.find(in->weapon);sel!=formSelectors.end())in->selector=sel->second;
 const auto row=rowOf(weapon);in->mag.capacity=row?gunRow(weapon,*row).capacity:30;
 in->mag.chamberLimit=in->leftMag.chamberLimit=row?chamberOf(weapon,*row):0;   // step 4c
 if(auto c=x->GetByType<RE::ExtraCharge>())c->charge=markerBase+static_cast<float>(id);
 else{auto added=new RE::ExtraCharge();added->charge=markerBase+static_cast<float>(id);x->Add(added);}
 return in;
}
// Install `partId`; an occupied slot swaps: the old part returns, the new one is used.
// Nothing changes unless every check passes.
inline Result install(std::string_view partId){
 std::scoped_lock guard(lock);
 if(!catalog.valid())return {Refusal::none,HZT("개조 부품 설정 파일이 올바르지 않습니다")};
 auto weapon=rightHandHaze();if(!weapon)return {Refusal::none,HZT("오른손에 헤이즈 총기를 장착하세요")};
 auto x=wornList(weapon);if(!x)return {Refusal::none,HZT("장착한 총기의 정보를 읽을 수 없습니다")};
 if(hazeRegistry::replaced(weapon)&&!extOf(weapon))return {Refusal::notAllowed,HZT("교체된 총은 본편 부품을 달 수 없습니다")};
 const auto row=*rowOf(weapon);
 if(extOf(weapon))return {Refusal::notAllowed,HZT("이 총기는 FO4 개조 방식입니다(자리별 외형 선택)")};   // P5a-2
 const char* why=nullptr;
 auto existing=heldInstance(weapon,x,false,why);
 const Loadout current=existing?existing->loadout:Loadout{};
 const auto refusal=canInstall(catalog,current,row,partId);if(refusal!=Refusal::none)return {refusal,text(refusal)};
 const auto index=*catalog.find(partId);auto item=availablePartItem(index);
 if(!purchaseItem(index))return {Refusal::unusable,HZT("공용 부품 아이템이 없습니다(ESP 확인)")};
 if(!item)return {Refusal::none,HZT("인벤토리에 해당 부품이 없습니다")};
 const auto slot=static_cast<std::size_t>(catalog.parts[index].slot);
 const auto old=current.parts[slot];
 auto returned=old!=none?purchaseItem(static_cast<std::size_t>(old)):nullptr;
 if(old!=none&&!returned)return {Refusal::unusable,HZT("기존 부품을 반환할 수 없습니다(ESP 확인)")};
 const auto transaction=hazeUpgradeKits::transact(true,[&]{return count(item);},
  [&](int n){player()->RemoveItem(item,n,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);},
  [&](int n){player()->AddObjectToContainer(item,nullptr,n,nullptr);},[&]{
   auto in=heldInstance(weapon,x,true,why);if(!in)return false;
   if(returned)player()->AddObjectToContainer(returned,nullptr,1,nullptr);
   in->loadout.parts[slot]=static_cast<std::int16_t>(index);
   markReset(*in);rename(x,weapon,*in);refresh();
   HAZE_DIAG_INFO("Mod install {} on {:08X} parts={} replaced={} material={:08X}",partId,weapon->GetFormID(),in->loadout.count(),old!=none,item->GetFormID());
   return true;
  });
 if(transaction!=hazeUpgradeKits::Result::ok)return {Refusal::none,why?why:HZT("부품 소모를 확인하지 못해 개조를 적용하지 않았습니다")};
 return {};
}
inline Result removeLook(std::size_t position);   // installLook of the default alias = back to the default
// did the look on position p use a kit? The record from install, else (older saves) the current pack value.
inline bool spentKit(const Instance& in,const hazePack::ModExt& e,std::size_t p){
 if(p<in.kitSpent.size()&&in.kitSpent[p]>=0)return in.kitSpent[p]==1;
 return p<in.looks.size()&&hazePack::paidLook(e,p,in.looks[p]);
}
// MODBLOCK: installing `look` takes off what stands on the positions it blocks (a paid look's kit
// comes back, as a swap). Called once the new look is in place.
inline void releaseBlocked(Instance& in,const hazePack::ModExt& e,std::size_t look,const RE::TESForm* weapon){
 if(look>=e.looks.size())return;
 for(const int b:e.looks[look].blocks){
  if(b<0||static_cast<std::size_t>(b)>=in.looks.size()||in.looks[static_cast<std::size_t>(b)]<0)continue;
  const auto old=in.looks[static_cast<std::size_t>(b)];const bool paid=spentKit(in,e,static_cast<std::size_t>(b));
  bool returned=false;
  if(paid){returned=refundKit(e.positions[static_cast<std::size_t>(b)]);   // the blocker wins; an unseen refund is owed
   if(!returned)SKSE::log::warn("Mod look {} blocks {}: kit refund for {} not seen - owed, paid at the next load / mod action",e.looks[look].id,
       e.positions[static_cast<std::size_t>(b)].id,e.looks[static_cast<std::size_t>(old)].id);}
  in.looks[static_cast<std::size_t>(b)]=none;in.kitSpent[static_cast<std::size_t>(b)]=-1;
  HAZE_DIAG_INFO("Mod look {} blocks {}: {} taken off on {:08X} (kit {})",e.looks[look].id,e.positions[static_cast<std::size_t>(b)].id,e.looks[static_cast<std::size_t>(old)].id,weapon?weapon->GetFormID():0,
      !paid?"none (free)":returned?"returned":"owed");
 }
}
// P5a-2: put look `look` on position `position` of the held FO4-style pack gun. One kit of the position is
// used; a look already there is swapped and its kit comes back (net: one kit for the new look, the old kit returned).
inline Result installLook(std::size_t position,std::size_t look){
 std::scoped_lock guard(lock);
 payOwedKits("mod action");
 auto weapon=rightHandHaze();if(!weapon)return {Refusal::none,HZT("오른손에 헤이즈 총기를 장착하세요")};
 const auto* e=extOf(weapon);if(!e)return {Refusal::notAllowed,HZT("이 총기는 자리별 외형 선택을 지원하지 않습니다")};
 if(position>=e->positions.size()||look>=e->looks.size()||e->looks[look].list!=e->positions[position].list)return {Refusal::notAllowed,text(Refusal::notAllowed)};
 auto x=wornList(weapon);if(!x)return {Refusal::none,HZT("장착한 총기의 정보를 읽을 수 없습니다")};
 const char* why=nullptr;auto existing=heldInstance(weapon,x,false,why);
 // a replaced core gun whose instance carries Haze parts keeps them (effects stay) and its
 // FO4 looks are not edited - no part is converted, consumed or silently changed.
 if(existing&&hazeRegistry::replaced(weapon)&&existing->loadout.count())return {Refusal::notAllowed,HZT("기존 헤이즈 부품이 장착된 총입니다. 기존 개조를 보존하기 위해 FO4 외형은 바꾸지 않습니다")};
 if(hazePack::defaultAlias(*e,position,look))return removeLook(position);   // the default = back to it
 const auto old=existing?existing->looks[position]:none;
 {   // G07-RAIL-01: the parent's rule for this child, then this look as a parent of installed children. Nothing changes on a refusal.
  static std::string why;const auto cur=existing?existing->looks:noLooks;
  if(const int blocker=hazePack::blockerOf(*e,cur,position);blocker>=0){   // MODBLOCK: the position is blocked by an installed look
   why=e->looks[static_cast<std::size_t>(blocker)].name+HZT(" 장착 중에는 달 수 없습니다");
   HAZE_DIAG_INFO("Mod look {}={} refused: blocked by {}",e->positions[position].id,e->looks[look].id,e->looks[static_cast<std::size_t>(blocker)].id);return {Refusal::notAllowed,why.c_str()};}
  if(!hazePack::allowedLook(*e,cur,position,static_cast<int>(look))){
   std::string names,ids;hazePack::eachParent(e->depends[position],[&](const hazePack::ExtParentRule& r){   // every parent position
    names+=(names.empty()?"":"·")+e->positions[static_cast<std::size_t>(r.parent)].name;ids+=(ids.empty()?"":",")+e->positions[static_cast<std::size_t>(r.parent)].id;});
   why=std::string(HZT("현재 "))+names+HZT(" 구성에서는 고를 수 없는 부품입니다");
   HAZE_DIAG_INFO("Mod look {}={} refused: not allowed under {}",e->positions[position].id,e->looks[look].id,ids);return {Refusal::notAllowed,why.c_str()};}
  if(const int c=hazePack::blockingChild(*e,cur,position,static_cast<int>(look));c>=0){
   why=std::string(HZT("먼저 "))+e->positions[static_cast<std::size_t>(c)].name+HZT(" 부품을 해제하세요");
   HAZE_DIAG_INFO("Mod look {}={} refused: installed child {} would not fit",e->positions[position].id,e->looks[look].id,e->positions[static_cast<std::size_t>(c)].id);return {Refusal::notAllowed,why.c_str()};}
 }
 if(old==static_cast<std::int16_t>(look))return {Refusal::samePart,text(Refusal::samePart)};
 // a kit is held only while a paid look is installed (hazePack::kitDelta).
 const bool oldPaid=existing&&old>=0?spentKit(*existing,*e,position):hazePack::paidLook(*e,position,old),newPaid=hazePack::paidLook(*e,position,static_cast<int>(look));
 if(existing)for(const int b:e->looks[look].blocks)   // a paid look it would take off must be refundable
  if(b>=0&&static_cast<std::size_t>(b)<existing->looks.size()&&static_cast<std::size_t>(b)!=position&&existing->looks[static_cast<std::size_t>(b)]>=0&&
     spentKit(*existing,*e,static_cast<std::size_t>(b))&&!extKit(e->positions[static_cast<std::size_t>(b)]))return {Refusal::unusable,HZT("키트를 반환할 수 없습니다(팩 ESP 확인)")};
 if(!newPaid){   // MODCOST free (position or look): no kit used; a paid look there gives its kit back
  RE::TESObjectMISC* back=nullptr;
  if(oldPaid){back=extKit(e->positions[position]);if(!back)return {Refusal::unusable,HZT("키트를 반환할 수 없습니다(팩 ESP 확인)")};}
  auto in=heldInstance(weapon,x,true,why);if(!in)return {Refusal::none,why?why:HZT("장착한 총기의 정보를 읽을 수 없습니다")};
  if(back&&!giveSeen(back))return {Refusal::unusable,HZT("키트 반환을 확인하지 못해 개조를 적용하지 않았습니다")};
  const auto before=in->looks;in->looks[position]=static_cast<std::int16_t>(look);in->kitSpent[position]=0;releaseBlocked(*in,*e,look,weapon);followFold(*e,*in,before);   // MODBLOCK; free
  markReset(*in);rename(x,weapon,*in);refresh();
  HAZE_DIAG_INFO("Mod look {}={} on {:08X} (free, no kit; kit returned={})",e->positions[position].id,e->looks[look].id,weapon->GetFormID(),back!=nullptr);
  return {};
 }
 if(oldPaid){   // paid -> paid keeps the kit already spent on this position (nothing taken, nothing given back)
  auto in=heldInstance(weapon,x,true,why);if(!in)return {Refusal::none,why?why:HZT("장착한 총기의 정보를 읽을 수 없습니다")};
  const auto before=in->looks;in->looks[position]=static_cast<std::int16_t>(look);in->kitSpent[position]=1;releaseBlocked(*in,*e,look,weapon);followFold(*e,*in,before);   // MODBLOCK
  markReset(*in);rename(x,weapon,*in);refresh();
  HAZE_DIAG_INFO("Mod look {}={} on {:08X} (paid swap, the kit stays spent)",e->positions[position].id,e->looks[look].id,weapon->GetFormID());
  return {};
 }
 auto kit=extKit(e->positions[position]);if(!kit)return {Refusal::unusable,HZT("이 자리의 개조 키트 아이템이 없습니다(팩 ESP 확인)")};
 if(count(kit)<1)return {Refusal::none,HZT("이 자리의 개조 키트가 없습니다")};
 const auto transaction=hazeUpgradeKits::transact(true,[&]{return count(kit);},
  [&](int n){player()->RemoveItem(kit,n,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);},
  [&](int n){player()->AddObjectToContainer(kit,nullptr,n,nullptr);},[&]{
   auto in=heldInstance(weapon,x,true,why);if(!in)return false;
   const auto before=in->looks;in->looks[position]=static_cast<std::int16_t>(look);in->kitSpent[position]=1;releaseBlocked(*in,*e,look,weapon);followFold(*e,*in,before);   // MODBLOCK; paid
   markReset(*in);rename(x,weapon,*in);refresh();   // [Mod N] counts the looks
   HAZE_DIAG_INFO("Mod look {}={} on {:08X} (one kit {:08X} spent)",e->positions[position].id,e->looks[look].id,weapon->GetFormID(),kit->GetFormID());
   return true;
  });
 if(transaction!=hazeUpgradeKits::Result::ok)return {Refusal::none,why?why:HZT("키트 소모를 확인하지 못해 개조를 적용하지 않았습니다")};
 return {};
}
inline Result removeLook(std::size_t position){
 std::scoped_lock guard(lock);
 payOwedKits("mod action");
 auto weapon=rightHandHaze();if(!weapon)return {Refusal::none,HZT("오른손에 헤이즈 총기를 장착하세요")};
 const auto* e=extOf(weapon);auto x=wornList(weapon);const char* why=nullptr;auto in=x?heldInstance(weapon,x,false,why):nullptr;
 // "remove" = back to the position's default (the base model there); the default itself cannot be removed.
 const bool hasDefault=e&&position<e->positions.size()&&e->positions[position].hasDefault;
 if(!e||!in||position>=e->positions.size()||in->looks[position]==none)return {Refusal::emptySlot,hasDefault?HZT("이미 기본 부품입니다"):text(Refusal::emptySlot)};
 if(const int c=hazePack::blockingChild(*e,in->looks,position,-1);c>=0){   // G07-RAIL-01: the default parent must fit the children
  static std::string why;why=std::string(HZT("먼저 "))+e->positions[static_cast<std::size_t>(c)].name+HZT(" 부품을 해제하세요");
  HAZE_DIAG_INFO("Mod look {} back to the default refused: installed child {} would not fit",e->positions[position].id,e->positions[static_cast<std::size_t>(c)].id);
  return {Refusal::notAllowed,why.c_str()};
 }
 const bool free=!spentKit(*in,*e,position);   // a free look returns nothing; what was spent
 if(!free){
  auto kit=extKit(e->positions[position]);if(!kit)return {Refusal::unusable,HZT("키트를 반환할 수 없습니다(팩 ESP 확인)")};
  if(!giveSeen(kit))return {Refusal::unusable,HZT("키트 반환을 확인하지 못해 해제하지 않았습니다")};
 }
 const auto before=in->looks;in->looks[position]=none;in->kitSpent[position]=-1;followFold(*e,*in,before);markReset(*in);rename(x,weapon,*in);refresh();
 HAZE_DIAG_INFO("Mod look {} back to the default on {:08X} (kit returned={})",e->positions[position].id,weapon->GetFormID(),!free);
 return {};
}
// (session load): an instance that still holds a position's default alias as an installed look (saved before
// the pack's MODDEFAULT) goes to "default" once. A paid position returns the one kit that install used (each installed look
// used one kit then); a free position returns nothing (logged). Not a look afterwards, so never refunded twice.
// F01 - no markReset here (rounds, ammo, owed action, tier stay; a lower capacity is clamped by the usual
// owner selection). F02 - a paid alias goes to the default only once the refund is proved (kit form found and the player's
// count rose by one); else it stays installed and is retried at the next load.
inline void normalizeDefaults(const char* why){
 std::scoped_lock guard(lock);
 auto p=player();if(!p)return;
 unsigned changed=0,kits=0,kept=0,away=0;const auto carried=carriedIds();   // carried guns only
 for(auto& [id,in]:instances){
  auto weapon=RE::TESForm::LookupByID(in.weapon);const auto* e=weapon?extOf(weapon):nullptr;if(!e)continue;
  if(!carried.contains(id)){if(std::any_of(in.looks.begin(),in.looks.end(),[](std::int16_t l){return l>=0;}))++away;continue;}
  for(std::size_t pos=0;pos<e->positions.size()&&pos<in.looks.size();++pos){
   const auto li=in.looks[pos];if(li<0||!hazePack::defaultAlias(*e,pos,static_cast<std::size_t>(li)))continue;
   const bool free=!spentKit(in,*e,pos);   // a free alias look returns nothing; what was spent
   const char* result="free, nothing returned";
   if(!free){
    auto kit=extKit(e->positions[pos]);
    if(!kit){++kept;SKSE::log::warn("Default option: instance {} ({:08X}) {}={} kept installed - kit form missing, retried next load ({})",id,in.weapon,
        e->positions[pos].id,e->looks[static_cast<std::size_t>(li)].id,why);continue;}
    const auto before=count(kit);
    p->AddObjectToContainer(kit,nullptr,1,nullptr);
    if(count(kit)<before+1){++kept;SKSE::log::warn("Default option: instance {} ({:08X}) {}={} kept installed - the kit refund was not seen, retried next load ({})",id,in.weapon,
        e->positions[pos].id,e->looks[static_cast<std::size_t>(li)].id,why);continue;}
    ++kits;result="one kit returned";
   }
   in.looks[pos]=none;in.kitSpent[pos]=-1;++changed;
   SKSE::log::info("Default option: instance {} ({:08X}) {}={} was installed as a look - now the default ({}; rounds {} kept, {})",id,in.weapon,
       e->positions[pos].id,e->looks[static_cast<std::size_t>(li)].id,result,in.mag.loaded,why);
  }
 }
 if(away)SKSE::log::info("Default options: {} instance(s) not carried - left for a later load ({})",away,why);
 if(!changed&&!kept)return;
 SKSE::log::info("Default options: {} position(s) normalised, {} kit(s) returned, {} kept for a retry",changed,kits,kept);
 if(changed){refresh();refreshNames();}
}
// a core gun whose model a pack replaced starts unmodified. At session load every saved
// instance of it that carries Haze parts loses them; each part comes back to the player as its purchase item (the slot kit).
// The upgrade tier stays. Not reversed when the pack is removed (the parts are already back in the inventory).
inline void convertReplaced(const char* why){
 std::scoped_lock guard(lock);
 auto p=player();if(!p||!catalog.valid())return;
 // a part is cleared only after its kit is seen in the inventory; the rest stays installed for the next load.
 unsigned guns=0,parts=0,missing=0,unseen=0,away=0;const auto carried=carriedIds();   // carried guns only
 for(auto& [id,in]:instances){
  auto weapon=RE::TESForm::LookupByID(in.weapon);if(!weapon||!hazeRegistry::replaced(weapon)||!in.loadout.count())continue;
  if(!carried.contains(id)){++away;continue;}
  ++guns;unsigned cleared=0;
  for(auto& index:in.loadout.parts){
   if(index==none)continue;
   auto item=purchaseItem(static_cast<std::size_t>(index));
   if(!item){++missing;continue;}
   if(!giveSeen(item)){++unseen;continue;}
   index=none;++parts;++cleared;
  }
  if(cleared)markReset(in);
  SKSE::log::info("Replaced gun {:08X} instance {}: {} Haze part(s) returned as kits, {} kept for the next load ({})",in.weapon,id,cleared,in.loadout.count(),why);
 }
 if(away)SKSE::log::info("Replaced guns: {} instance(s) with Haze parts not carried - converted at a later load ({})",away,why);
 if(!guns)return;
 SKSE::log::info("Replaced guns: {} instance(s), {} part(s) returned, {} without an item, {} refund(s) not seen (kept, retried next load)",guns,parts,missing,unseen);
 if(parts)RE::SendHUDMessage::ShowHUDMessage(HZT("교체된 총기의 기존 헤이즈 부품을 제거하고 키트로 돌려드렸습니다"));
 if(parts)refresh();
}
// a saved look the pack no longer offers on a position it still has (its ID changed in a
// pack update) returns the position's slot kit once (owed when not seen) and is dropped; a free position returns nothing. A look
// whose position or pack is gone stays kept (the pack may come back). Carried guns only.
inline void refundChangedLooks(const char* why){
 std::scoped_lock guard(lock);
 const auto carried=carriedIds();unsigned kits=0,owed=0,dropped=0;
 for(auto& [id,in]:instances){
  if(in.keptLooks.empty()||!carried.contains(id))continue;
  auto weapon=RE::TESForm::LookupByID(in.weapon);const auto* e=weapon?extOf(weapon):nullptr;if(!e)continue;
  const auto iid=id;const auto form=in.weapon;
  std::erase_if(in.keptLooks,[&](const std::pair<std::string,std::string>& k){
   std::size_t p=0;while(p<e->positions.size()&&e->positions[p].id!=k.first)++p;
   if(p>=e->positions.size())return false;   // the position is gone: kept
   ++dropped;const bool free=hazePack::freePosition(*e,p)||!e->positions[p].kitLocal;
   if(!free){if(refundKit(e->positions[p]))++kits;else ++owed;}
   SKSE::log::info("Weapon looks: instance {} ({:08X}) {}={} is no longer offered by the pack - dropped ({})",iid,form,k.first,k.second,
       free?"free position, nothing returned":"one slot kit returned or owed");
   return true;});
 }
 if(!dropped)return;
 SKSE::log::info("Weapon looks: {} changed look(s) dropped, {} kit(s) returned, {} owed ({})",dropped,kits,owed,why);
 refresh();
}
// the mod window's numbers - the held state without the crouch_still brace (it is not a constant effect).
inline Modifiers workbenchMods(const RE::TESForm* weapon){
 if(!weapon)return {};
 if(!braced.load())return activeFor(weapon);
 std::scoped_lock guard(lock);
 const auto a=std::atomic_load(&published);
 if(a&&a->id&&a->weapon==weapon->GetFormID())if(const auto* in=find(a->id))return modifiersOf(*in,false);
 if(a&&a->probe&&a->probe==weapon->GetFormID()){Instance in{};in.weapon=a->probe;in.folded=packFold(extOf(weapon),noLooks,a->folded);return modifiersOf(in,false);}
 return activeFor(weapon);
}
inline Result remove(Slot slot){
 std::scoped_lock guard(lock);
 auto weapon=rightHandHaze();if(!weapon)return {Refusal::none,HZT("오른손에 헤이즈 총기를 장착하세요")};
 auto x=wornList(weapon);const char* why=nullptr;auto in=x?heldInstance(weapon,x,false,why):nullptr;
 if(!in)return {Refusal::emptySlot,text(Refusal::emptySlot)};
 const auto refusal=canRemove(in->loadout,slot);if(refusal!=Refusal::none)return {refusal,text(refusal)};
 const auto index=in->loadout.parts[static_cast<std::size_t>(slot)];
 auto returned=index>=0?purchaseItem(static_cast<std::size_t>(index)):nullptr;
 if(!returned)return {Refusal::unusable,HZT("부품을 반환할 수 없습니다(ESP 확인)")};
 if(!giveSeen(returned))return {Refusal::unusable,HZT("부품 반환을 확인하지 못해 해제하지 않았습니다")};
 in->loadout.parts[static_cast<std::size_t>(slot)]=none;
 markReset(*in);
 rename(x,weapon,*in);
 refresh();
 HAZE_DIAG_INFO("Mod remove slot={} from {:08X} parts={}",static_cast<int>(slot),weapon->GetFormID(),in->loadout.count());
 return {};
}
// (pack session request): "개조 초기화" - the held gun back to its base state. User choices: every part
// returns as with a one-slot removal (core part = its purchase item, pack paid position = one kit, free position = nothing; each
// return is seen in the inventory before that slot clears, else the slot stays), finish / receiver / fire mode / per-gun
// settings (laser, flashlight, folds, reticle, second sight) go to the default, the tier stays. Data-driven for every gun
// (core slots, any pack position). Saved looks the pack no longer offers (keptLooks) are not touched.
inline bool atDefault(RE::TESObjectWEAP* weapon){
 if(!weapon)return true;
 const auto form=weapon->GetFormID();auto x=wornList(weapon);const auto* in=x?find(idOf(x)):nullptr;if(in&&in->weapon!=form)in=nullptr;
 if(!in){
  const auto f=formFolded.find(form);const auto s=formSelectors.find(form);
  return (f==formFolded.end()||!f->second)&&(s==formSelectors.end()||s->second==hazeAttach::unset);
 }
 return !in->loadout.count()&&std::none_of(in->looks.begin(),in->looks.end(),[](std::int16_t l){return l>=0;})&&
     !in->laserOn&&!in->flashOn&&!in->folded&&!in->reticle&&!in->altAim&&in->selector==hazeAttach::unset;
}
inline Result resetAll(){
 std::scoped_lock guard(lock);
 payOwedKits("mod action");
 auto weapon=rightHandHaze();if(!weapon)return {Refusal::none,HZT("오른손에 헤이즈 총기를 장착하세요")};
 if(atDefault(weapon))return {Refusal::none,HZT("이미 기본 상태입니다")};
 auto x=wornList(weapon);const char* why=nullptr;auto in=x?heldInstance(weapon,x,false,why):nullptr;
 const auto form=weapon->GetFormID();
 if(!in){formFolded.erase(form);formSelectors.erase(form);refresh();HAZE_DIAG_INFO("Mod reset {:08X}: form settings back to the default",form);return {};}
 unsigned parts=0,looks=0,kits=0,kept=0;
 for(auto& index:in->loadout.parts){
  if(index==none)continue;
  auto item=purchaseItem(static_cast<std::size_t>(index));
  if(!item||!giveSeen(item)){++kept;continue;}
  index=none;++parts;
 }
 if(const auto* e=extOf(weapon)){
  // Pack review (-20): children before parents (MODALLOW / MODVARIANT depth, deepest first), and a parent whose child
  // had to stay (return not seen) stays too - never a child left under a default parent that its rules do not allow.
  const std::size_t n=std::min(e->positions.size(),in->looks.size());
  std::vector<int> depth(n,0);
  for(std::size_t c=0;c<n&&c<e->depends.size();++c){
   std::vector<int> todo;hazePack::eachParent(e->depends[c],[&](const hazePack::ExtParentRule& r){todo.push_back(r.parent);});
   std::vector<char> seen(n,0);int d=0;
   while(!todo.empty()&&d<static_cast<int>(n)){++d;std::vector<int> next;
    for(const int p:todo)if(p>=0&&static_cast<std::size_t>(p)<n&&!seen[static_cast<std::size_t>(p)]){seen[static_cast<std::size_t>(p)]=1;
     if(static_cast<std::size_t>(p)<e->depends.size())hazePack::eachParent(e->depends[static_cast<std::size_t>(p)],[&](const hazePack::ExtParentRule& r){next.push_back(r.parent);});}
    todo.swap(next);}
   depth[c]=d;
  }
  std::vector<std::size_t> order(n);for(std::size_t i=0;i<n;++i)order[i]=i;
  std::stable_sort(order.begin(),order.end(),[&](std::size_t a,std::size_t b){return depth[a]>depth[b];});
  std::vector<char> stays(n,0);
  auto keptChildOf=[&](std::size_t p){
   for(std::size_t c=0;c<n&&c<e->depends.size();++c){if(!stays[c])continue;bool hit=false;
    hazePack::eachParent(e->depends[c],[&](const hazePack::ExtParentRule& r){hit=hit||r.parent==static_cast<int>(p);});if(hit)return true;}
   return false;};
  for(const auto pos:order){
   if(in->looks[pos]<0)continue;
   if(keptChildOf(pos)){stays[pos]=1;++kept;continue;}
   if(spentKit(*in,*e,pos)){
    auto kit=extKit(e->positions[pos]);
    if(!kit||!giveSeen(kit)){stays[pos]=1;++kept;continue;}
    ++kits;
   }
   in->looks[pos]=none;in->kitSpent[pos]=-1;++looks;
  }
 }
 in->laserOn=in->flashOn=false;in->folded=0;in->reticle=0;in->altAim=false;in->selector=hazeAttach::unset;
 if(parts||looks)markReset(*in);
 rename(x,weapon,*in);refresh();
 SKSE::log::info("Mod reset {:08X} instance {}: {} part(s) returned, {} look(s) back to the default ({} kit(s) returned), {} kept (return not seen), tier {} kept",
     form,equippedId,parts,looks,kits,kept,in->loadout.tier);
 if(kept)return {Refusal::none,HZT("일부 부품은 반환을 확인하지 못해 남겨 두었습니다")};
 return {};
}
// One matching kit per tier step, no gold: parts stay, magazine empties,
// the name changes (T1)->(T2); the tier is not counted in [Mod N].
inline Result upgrade(){
 std::scoped_lock guard(lock);
 if(!catalog.valid())return {Refusal::none,HZT("개조 부품 설정 파일이 올바르지 않습니다")};
 auto weapon=rightHandHaze();if(!weapon)return {Refusal::none,HZT("오른손에 헤이즈 총기를 장착하세요")};
 auto x=wornList(weapon);if(!x)return {Refusal::none,HZT("장착한 총기의 정보를 읽을 수 없습니다")};
 const auto row=*rowOf(weapon);
 const char* why=nullptr;auto existing=heldInstance(weapon,x,false,why);
 const Loadout current=existing?existing->loadout:Loadout{};
 const auto tv=tiersOf(weapon,row);   // pack TIER
 const auto can=tierUpgradable(weapon,row)?canUpgrade(tv,current):Upgrade::noTarget;   // P5a-2
 if(can==Upgrade::maxTier)return {Refusal::none,HZT("이미 최고 티어입니다")};
 if(can!=Upgrade::ok)return {Refusal::none,HZT("이 총기의 다음 티어 강화 목표가 아직 없습니다")};
 const auto kitIndex=hazeUpgradeKits::forCurrentTier(currentTier(tv,current));
 auto kit=kitIndex?upgradeKits[*kitIndex]:nullptr;
 if(!kit)return {Refusal::none,HZT("강화 키트 아이템을 찾을 수 없습니다(ESP 확인)")};
 const auto result=hazeUpgradeKits::transact(true,[&]{return count(kit);},
  [&](int n){player()->RemoveItem(kit,n,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);},
  [&](int n){player()->AddObjectToContainer(kit,nullptr,n,nullptr);},[&]{
   auto in=heldInstance(weapon,x,true,why);if(!in)return false;
   in->loadout.tier=hazeUpgradeKits::catalog[*kitIndex].nextTier;
   markReset(*in);rename(x,weapon,*in);refresh();return true;
  });
 if(result==hazeUpgradeKits::Result::missing)return {Refusal::none,HZT("해당 티어의 총기 개량 키트 1개가 필요합니다")};
 if(result==hazeUpgradeKits::Result::consumptionFailed){
  SKSE::log::warn("Tier upgrade kit consumption failed: weapon={:08X} kit={:08X}",weapon->GetFormID(),kit->GetFormID());
  return {Refusal::none,HZT("강화 키트 소모를 확인하지 못했습니다. 강화는 적용하지 않았습니다")};
 }
 if(result!=hazeUpgradeKits::Result::ok)return {Refusal::none,why?why:HZT("강화를 적용하지 못했습니다. 키트를 반환했습니다")};
 HAZE_DIAG_INFO("Tier upgrade {:08X} -> T{} kit={:08X} consumed=1 gold=0",weapon->GetFormID(),hazeUpgradeKits::catalog[*kitIndex].nextTier,kit->GetFormID());
 return {};
}
inline Loadout loadoutOfEquipped(){
 std::scoped_lock guard(lock);
 auto in=find(equippedId);return in?in->loadout:Loadout{};
}

// P5a: every old part item in the player's inventory becomes one kit of its
// slot. Main thread. Installed parts are untouched (saves keep their part ids). A failed add returns the removed items.
inline unsigned convertLegacyParts(const char* reason){
 std::scoped_lock guard(lock);
 auto p=player();if(!p||legacyParts.empty())return 0;
 unsigned converted=0;
 for(const auto& [item,slot]:legacyParts){
  const int n=count(item);if(n<=0)continue;
  auto kit=slot<kitForms.size()?kitForms[slot]:nullptr;if(!kit)continue;
  const int before=count(kit);
  p->RemoveItem(item,n,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);
  const int removed=n-count(item);if(removed<=0)continue;
  p->AddObjectToContainer(kit,nullptr,removed,nullptr);
  const int added=count(kit)-before;
  if(added!=removed){if(added>0)p->RemoveItem(kit,added,RE::ITEM_REMOVE_REASON::kRemove,nullptr,nullptr);p->AddObjectToContainer(item,nullptr,removed,nullptr);
   SKSE::log::warn("Weapon mods: kit conversion of {:08X} rolled back (removed {} added {})",item->GetFormID(),removed,added);continue;}
  converted+=static_cast<unsigned>(removed);
 }
 if(converted)SKSE::log::info("Weapon mods: {} old part item(s) converted to slot kits ({})",converted,reason);
 return converted;
}
// ---- load / save ------------------------------------------------------------------
inline void init(){
 std::scoped_lock guard(lock);
 catalog={};items.fill(nullptr);purchaseItems.fill(nullptr);upgradeKits.fill(nullptr);
 std::ifstream in("Data/SKSE/Plugins/HazeWeaponMods.txt",std::ios::binary);std::string line;
 while(std::getline(in,line))parseLine(catalog,line);
 auto d=RE::TESDataHandler::GetSingleton();std::size_t usable=0,tiers=0;
 for(std::size_t i=0;i<catalog.parts.size();++i){
  auto& p=catalog.parts[i];
  // an item from another plugin is its own purchase form (no Haze alias).
  const std::string plugin=p.itemPlugin.empty()?"Haze_Arsenal.esp":p.itemPlugin;
  const auto common=hazePartInventory::physicalItemLocal(p);
  items[i]=purchaseItems[i]=common&&d?d->LookupForm<RE::TESObjectMISC>(common,plugin):nullptr;
  if(!p.itemPlugin.empty()&&!items[i])SKSE::log::warn("Weapon mods: part {} item {:X}@{} not loaded; part disabled",p.id,p.item,p.itemPlugin);
  if(!items[i]||!purchaseItems[i])p.usable=false;
  usable+=p.usable;
 }
 // P5a: kits and the old products to convert (every old part item and product of a Haze part, by its slot).
 legacyParts.clear();
 for(std::size_t k=0;k<kitForms.size();++k){kitForms[k]=d?d->LookupForm<RE::TESObjectMISC>(hazePartKits::catalog[k].local,"Haze_Arsenal.esp"):nullptr;
  if(!kitForms[k])SKSE::log::error("Weapon mods: kit {:06X} missing (install the matching Haze_Arsenal.esp)",hazePartKits::catalog[k].local);}
 packKitForms.clear();   // after hazeRegistry::build (pack guns and REPLACE entries bound)
 for(std::size_t s=0;s<hazeRegistry::slots;++s)if(const auto* g=hazePacks::modelOf(s);g&&g->ext)for(const auto& p:g->ext->positions){
  auto kit=extKit(p);
  if(kit&&std::find(kitForms.begin(),kitForms.end(),kit)==kitForms.end()&&std::find(packKitForms.begin(),packKitForms.end(),kit)==packKitForms.end()&&packKitForms.size()<16)
   packKitForms.push_back(kit);
 }
 for(auto kit:packKitForms)SKSE::log::info("Weapon mods: pack kit {:08X} '{}' sold and priced with the Haze kits",kit->GetFormID(),kit->GetName());
 // a core kit is sold only when a usable core part of its slot or a pack position paid with it exists.
 for(std::size_t k=0;k<kitForms.size();++k){
  bool used=false;
  for(const auto& p:catalog.parts)if(p.usable&&p.itemPlugin.empty()&&static_cast<unsigned>(p.slot)==hazePartKits::catalog[k].slot)used=true;
  for(std::size_t s=0;!used&&kitForms[k]&&s<hazeRegistry::slots;++s)if(const auto* g=hazePacks::modelOf(s);g&&g->ext)
   for(const auto& q:g->ext->positions)if(!q.free&&extKit(q)==kitForms[k]){used=true;break;}   // (review A L5): a free position needs no kit
  kitSold[k]=used&&kitForms[k]!=nullptr;
  if(kitForms[k]&&!used)SKSE::log::info("Weapon mods: kit {:06X} '{}' not sold - no core part or pack position uses it",hazePartKits::catalog[k].local,kitForms[k]->GetName());
 }
 // (FB): the MODDEFAULT looks that give effects in the default state.
 for(std::size_t s=0;s<hazeRegistry::slots;++s)if(const auto* g=hazePacks::modelOf(s);g&&g->ext)for(const auto& pos:g->ext->positions){
  if(!pos.hasDefault||pos.defaultLook<0||static_cast<std::size_t>(pos.defaultLook)>=g->ext->looks.size())continue;
  const auto& l=g->ext->looks[static_cast<std::size_t>(pos.defaultLook)];
  const auto n=std::count_if(l.effects.begin(),l.effects.end(),[&](const auto& x){return hazePack::effectful(x)&&(!hazePack::laserGated(l)||hazePack::alwaysOn(x));});
  if(n)SKSE::log::info("Haze pack default look effects: {} {} {} {} fields",g->name,pos.id,l.id,n);
  if(!l.tierEffects.empty())SKSE::log::info("Haze pack default look tier values: {} {} {} {} lines",g->name,pos.id,l.id,l.tierEffects.size());
 }
 for(const auto& p:catalog.parts){
  if(!p.itemPlugin.empty()||!p.item)continue;
  for(const auto local:{p.item,hazePartItems::canonical(p.item)}){
   if(hazePartKits::of(local))continue;
   auto form=d?d->LookupForm<RE::TESObjectMISC>(local,"Haze_Arsenal.esp"):nullptr;
   if(form&&std::none_of(legacyParts.begin(),legacyParts.end(),[&](const auto& e){return e.first==form;}))legacyParts.emplace_back(form,static_cast<unsigned>(p.slot));
  }
 }
 for(const auto& row:catalog.tiers)for(const auto& step:row)tiers+=step.present;
 for(std::size_t i=0;i<upgradeKits.size();++i){
  // LookupForm<T> compares T::FORMTYPE; TESBoundObject inherits None and rejects MISC.
  upgradeKits[i]=d?d->LookupForm<RE::TESObjectMISC>(hazeUpgradeKits::catalog[i].local,"Haze_Arsenal.esp"):nullptr;
  if(!upgradeKits[i])SKSE::log::error("Tier upgrade kit missing: local={:06X}",hazeUpgradeKits::catalog[i].local);
 }
 if(!catalog.versionOk)SKSE::log::warn("Weapon mods: HazeWeaponMods.txt missing or wrong version; modification and tiers off");
 SKSE::log::info("Weapon mods: parts={} usable={} tierSteps={} rejectedLines={}",catalog.parts.size(),usable,tiers,catalog.rejectedLines);
}
inline void reset(){
 std::scoped_lock guard(lock);
 ++epoch;   // deferred events of the previous session are stale
 instances.clear();dormant.clear();keptKits.clear();owedKits.clear();formSelectors.clear();formFolded.clear();nextId=1;equippedId=0;appliedSpeed=0;
 std::atomic_store(&published,std::make_shared<const Active>());
}
template<class T>bool put(SKSE::SerializationInterface* s,const T& v){return s->WriteRecordData(&v,sizeof(T));}
template<class T>bool get(SKSE::SerializationInterface* s,T& v){return s->ReadRecordData(&v,sizeof(T))==sizeof(T);}
struct WorkingMagazineView{
 std::uint32_t owner=0;
 RE::FormID weapon=0,ammo=0;
 const ufg::Magazine* magazine=nullptr;
 bool leftHand=false;
};
inline void save(SKSE::SerializationInterface* s,const WorkingMagazineView& view){
 std::scoped_lock guard(lock);
 if(!s->OpenRecord(record,recordVersion)){SKSE::log::error("Weapon mods: save failed");return;}
 const std::uint32_t n=static_cast<std::uint32_t>(instances.size()+dormant.size());   // dormant instances too
 put(s,nextId);put(s,appliedSpeed);put(s,n);
 for(const auto& [id,in]:instances){
  put(s,id);put(s,in.weapon);put(s,in.loadout.tier);
  for(auto index:in.loadout.parts){
   const std::string pid=index>=0&&static_cast<std::size_t>(index)<catalog.parts.size()?catalog.parts[index].id:std::string();
   const auto len=static_cast<std::uint8_t>(std::min<std::size_t>(pid.size(),64));put(s,len);if(len)s->WriteRecordData(pid.data(),len);
  }
  const bool working=view.magazine&&view.owner==id&&view.weapon==in.weapon;
  const auto& m=working&&!view.leftHand?*view.magazine:in.mag;
  const auto& left=working&&view.leftHand?*view.magazine:in.leftMag;
  // Both hands share the material. The selected-ammo fallback is not proof
  // for existing rounds. Only a matching, previously bound type can be saved.
  const auto savedAmmo=in.ammo&&(!working||in.ammo==view.ammo)?in.ammo:0;
  const bool empty=in.resetPending||!savedAmmo;
  const std::int32_t loaded=empty?0:m.loaded;
  const std::uint32_t flags=(m.fault?1u:0u)|(!empty&&m.needsCycle?2u:0u)|(!empty&&m.cycleBlocked?4u:0u)|(!empty&&m.needsCycle&&m.afterLoadOwed?8u:0u);   // 8 afterload close
  put(s,loaded);put(s,m.sequence);put(s,m.shots);put(s,flags);
  put(s,savedAmmo);                                           // v2
  put(s,hazeAkimbo::saveMagazine(left,empty));                  // v3 exact 16-byte suffix
  // v4: installed FO4 looks as (position id, look id) - indices would not survive a pack edit.
  const auto* e=extOf(RE::TESForm::LookupByID(in.weapon));
  std::vector<std::pair<std::string,std::string>> looks;
  if(e)for(std::size_t p=0;p<e->positions.size()&&p<in.looks.size();++p){const auto li=in.looks[p];
   if(li>=0&&static_cast<std::size_t>(li)<e->looks.size())looks.emplace_back(e->positions[p].id,e->looks[static_cast<std::size_t>(li)].id);}
  for(const auto& k:in.keptLooks)if(looks.size()<255&&std::none_of(looks.begin(),looks.end(),[&](const auto& x){return x.first==k.first;}))looks.push_back(k);
  put(s,static_cast<std::uint8_t>(looks.size()));
  for(const auto& [pid,lid]:looks)for(const auto* str:{&pid,&lid}){const auto len=static_cast<std::uint8_t>(std::min<std::size_t>(str->size(),64));put(s,len);if(len)s->WriteRecordData(str->data(),len);}
 }
 for(const auto& d:dormant){   // exactly as read
  put(s,d.id);put(s,d.weapon);put(s,d.tier);
  for(std::size_t i=0;i<Loadout{}.parts.size();++i){const std::string pid=i<d.parts.size()?d.parts[i]:std::string();
   const auto len=static_cast<std::uint8_t>(std::min<std::size_t>(pid.size(),64));put(s,len);if(len)s->WriteRecordData(pid.data(),len);}
  put(s,d.loaded);put(s,d.sequence);put(s,d.shots);put(s,d.flags);put(s,d.ammo);put(s,d.left);
  put(s,static_cast<std::uint8_t>(std::min<std::size_t>(d.looks.size(),255)));
  for(std::size_t j=0;j<d.looks.size()&&j<255;++j)for(const auto* str:{&d.looks[j].first,&d.looks[j].second}){
   const auto len=static_cast<std::uint8_t>(std::min<std::size_t>(str->size(),64));put(s,len);if(len)s->WriteRecordData(str->data(),len);}
 }
 // 'HZAT' v1 = count, then (kind 0 instance id | 1 form id, flags bit 1 laser / 2 flashlight, selector).
 // flags bit 4 bipod folded / 8 stock folded (older DLLs ignore them; the default is open).
 if(!s->OpenRecord(attachRecord,1)){SKSE::log::error("Weapon attachments: save failed");return;}
 std::uint32_t count=0;
 for(const auto& [id,in]:instances)count+=in.laserOn||in.flashOn||in.selector!=hazeAttach::unset||in.folded||in.reticle||in.altAim;
 for(const auto& d:dormant)count+=d.hasAttach;
 std::map<RE::FormID,std::pair<std::uint8_t,std::uint8_t>> forms;   // form -> (fold bits, selector)
 for(const auto& [form,sel]:formSelectors)if(sel!=hazeAttach::unset)forms[form]={std::uint8_t{0},sel};
 for(const auto& [form,bits]:formFolded)if(bits)forms.try_emplace(form,std::uint8_t{0},hazeAttach::unset).first->second.first=bits;
 count+=static_cast<std::uint32_t>(forms.size());
 put(s,count);
 for(const auto& [id,in]:instances)if(in.laserOn||in.flashOn||in.selector!=hazeAttach::unset||in.folded||in.reticle||in.altAim){   // bits 4-6 reticle,: bit 7 second sight
  put(s,std::uint8_t{0});put(s,id);put(s,static_cast<std::uint8_t>((in.laserOn?1u:0u)|(in.flashOn?2u:0u)|((in.folded&3u)<<2)|((in.reticle&7u)<<4)|(in.altAim?0x80u:0u)));put(s,in.selector);}
 for(const auto& d:dormant)if(d.hasAttach){put(s,std::uint8_t{0});put(s,d.id);put(s,d.attach);put(s,d.selector);}
 for(const auto& [form,st]:forms){put(s,std::uint8_t{1});put(s,form);put(s,static_cast<std::uint8_t>((st.first&3u)<<2));put(s,st.second);}
 // then the folded sights - count, (0 instance id | 1 form id); older DLLs stop before this tail, older saves end here.
 {std::vector<std::pair<std::uint8_t,std::uint32_t>> sights;
  for(const auto& [id,in]:instances)if((in.folded>>hazePack::foldSight)&1u)sights.emplace_back(std::uint8_t{0},id);
  for(const auto& [form,bits]:formFolded)if((bits>>hazePack::foldSight)&1u)sights.emplace_back(std::uint8_t{1},form);
  put(s,static_cast<std::uint32_t>(sights.size()));for(const auto& [k,key]:sights){put(s,k);put(s,key);}}
 // 'HZKS' v1 = count, then (instance id, n, n x (position id, spent 0/1)).
 if(!s->OpenRecord(kitRecord,1)){SKSE::log::error("Weapon looks kit record: save failed");return;}
 std::vector<std::pair<std::uint32_t,std::vector<std::pair<std::string,std::uint8_t>>>> rows;
 for(const auto& [id,in]:instances){const auto* e=extOf(RE::TESForm::LookupByID(in.weapon));if(!e)continue;std::vector<std::pair<std::string,std::uint8_t>> r;
  for(std::size_t p=0;p<e->positions.size()&&p<in.looks.size();++p)if(in.looks[p]>=0&&in.kitSpent[p]>=0)r.emplace_back(e->positions[p].id,static_cast<std::uint8_t>(in.kitSpent[p]));
  if(!r.empty())rows.emplace_back(id,std::move(r));}
 for(const auto& [id,r]:keptKits){   // rows of instances without their pack, as read
  const auto* in=find(id);const bool keep=in?extOf(RE::TESForm::LookupByID(in->weapon))==nullptr:std::any_of(dormant.begin(),dormant.end(),[&](const Dormant& d){return d.id==id;});
  if(keep&&!r.empty())rows.emplace_back(id,r);}
 put(s,static_cast<std::uint32_t>(rows.size()));
 for(const auto& [id,r]:rows){put(s,id);put(s,static_cast<std::uint8_t>(std::min<std::size_t>(r.size(),255)));
  for(std::size_t j=0;j<r.size()&&j<255;++j){const auto len=static_cast<std::uint8_t>(std::min<std::size_t>(r[j].first.size(),64));put(s,len);if(len)s->WriteRecordData(r[j].first.data(),len);put(s,r[j].second);}}
 // then the owed kits (n, n x (plugin, local id, count)).
 put(s,static_cast<std::uint16_t>(owedKits.size()));
 for(const auto& o:owedKits){const auto len=static_cast<std::uint8_t>(std::min<std::size_t>(o.plugin.size(),255));put(s,len);if(len)s->WriteRecordData(o.plugin.data(),len);put(s,o.local);put(s,o.count);}
}
// After 'UFGX': the kit record of each installed look. Unknown instances / positions are skipped (= unknown).
inline void loadKits(SKSE::SerializationInterface* s,std::uint32_t version){
 std::scoped_lock guard(lock);
 if(version!=1){SKSE::log::warn("Weapon looks kit record: unknown version {}",version);return;}
 std::uint32_t n=0;if(!get(s,n)||n>maxInstances)return;
 unsigned applied=0;
 for(std::uint32_t k=0;k<n;++k){std::uint32_t id=0;std::uint8_t m=0;if(!get(s,id)||!get(s,m))return;
  auto in=find(id);const auto* e=in?extOf(RE::TESForm::LookupByID(in->weapon)):nullptr;
  std::vector<std::pair<std::string,std::uint8_t>> raw;   // kept when the pack is not loaded
  for(std::uint8_t j=0;j<m;++j){std::uint8_t len=0,spent=0;if(!get(s,len))return;std::string pid(len,'\0');if(len&&s->ReadRecordData(pid.data(),len)!=len)return;if(!get(s,spent))return;
   if(e){for(std::size_t p=0;p<e->positions.size()&&p<in->kitSpent.size();++p)if(e->positions[p].id==pid&&in->looks[p]>=0){in->kitSpent[p]=spent?1:0;++applied;}}
   else raw.emplace_back(std::move(pid),spent);}
  if(!e&&!raw.empty()&&keptKits.size()<maxInstances)keptKits[id]=std::move(raw);}
 std::uint16_t owed=0;if(!get(s,owed)||owed>256)return;
 for(std::uint16_t k=0;k<owed;++k){std::uint8_t len=0;if(!get(s,len))return;OwedKit o;o.plugin.assign(len,'\0');if(len&&s->ReadRecordData(o.plugin.data(),len)!=len)return;
  if(!get(s,o.local)||!get(s,o.count))return;if(o.count)owedKits.push_back(std::move(o));}
 SKSE::log::info("Weapon looks kit record: {} installed look(s) know their kit, {} kit stack(s) owed",applied,owedKits.size());
}
// After 'UFGX' (saved first, so its instances exist). Unknown instances and forms are skipped.
inline void loadAttachments(SKSE::SerializationInterface* s,std::uint32_t version){
 std::scoped_lock guard(lock);
 if(version!=1){SKSE::log::warn("Weapon attachments: unknown record version {}",version);return;}
 std::uint32_t n=0;if(!get(s,n)||n>2*maxInstances)return;
 unsigned applied=0;
 for(std::uint32_t k=0;k<n;++k){
  std::uint8_t kind=0,flags=0,sel=hazeAttach::unset;std::uint32_t key=0;
  if(!get(s,kind)||!get(s,key)||!get(s,flags)||!get(s,sel))return;
  if(sel!=hazeAttach::unset&&sel!=hazeAttach::safe&&sel>hazeAttach::bolt)sel=hazeAttach::unset;
  if(kind==0){if(auto in=find(key)){in->laserOn=(flags&1)!=0;in->flashOn=(flags&2)!=0;in->folded=static_cast<std::uint8_t>((flags>>2)&3u);in->selector=sel;
   {const auto r=static_cast<std::uint8_t>((flags>>4)&7u);in->reticle=r<=6?r:std::uint8_t{0};}in->altAim=(flags&0x80u)!=0;++applied;}
   else for(auto& d:dormant)if(d.id==key){d.hasAttach=true;d.attach=flags;d.selector=sel;}}   // kept with the dormant instance
  else if(kind==1){RE::FormID resolved=0;if(s->ResolveFormID(key,resolved)){if(sel!=hazeAttach::unset)formSelectors[resolved]=sel;
   if(const auto b=static_cast<std::uint8_t>((flags>>2)&3u))formFolded[resolved]=b;++applied;}}   // form fold bits
 }
 std::uint32_t sn=0;   // the folded-sight tail (absent in older saves)
 if(get(s,sn)&&sn<=2*maxInstances)for(std::uint32_t k=0;k<sn;++k){std::uint8_t kind=0;std::uint32_t key=0;if(!get(s,kind)||!get(s,key))break;
  const auto bit=static_cast<std::uint8_t>(1u<<hazePack::foldSight);
  if(kind==0){if(auto in=find(key))in->folded|=bit;}
  else if(kind==1){RE::FormID resolved=0;if(s->ResolveFormID(key,resolved))formFolded[resolved]|=bit;}}
 SKSE::log::info("Weapon attachments: {} of {} saved states restored, {} folded sight state(s)",applied,n,sn);
}
// Instances whose gun no longer exists or whose part ids are gone keep their number
// (the item may still be in some container) but lose the missing parts silently.
inline void load(SKSE::SerializationInterface* s,std::uint32_t version,std::uint32_t){
 std::scoped_lock guard(lock);
 if(version<1||version>recordVersion){SKSE::log::warn("Weapon mods: unknown record version {}",version);return;}
 std::uint32_t n=0;
 // an unreadable header does not restart the ids at 1 (old item markers would collide); a cut record is logged.
 if(!get(s,nextId)||!get(s,appliedSpeed)||!get(s,n)||n>maxInstances){SKSE::log::error("Weapon mods: record header unreadable - ids restart at {}",maxInstances/2+1);instances.clear();nextId=maxInstances/2+1;return;}
 auto cut=[&](std::uint32_t k){SKSE::log::error("Weapon mods: record cut at instance {}/{} - the rest is not read",k,n);};
 if(!std::isfinite(appliedSpeed))appliedSpeed=0;
 for(std::uint32_t k=0;k<n;++k){
  std::uint32_t id=0;RE::FormID saved=0,resolved=0,savedAmmo=0,resolvedAmmo=0;std::uint8_t tier=0;
  if(!get(s,id)||!get(s,saved)||!get(s,tier)){cut(k);return;}
  Instance in;in.loadout.tier=tier<=maxTier?tier:0;
  std::vector<std::string> pids;   // kept for a dormant instance
  for(auto& index:in.loadout.parts){
   std::uint8_t len=0;if(!get(s,len)){cut(k);return;}std::string pid(len,'\0');
   if(len&&s->ReadRecordData(pid.data(),len)!=len){cut(k);return;}
   const auto found=len?catalog.find(pid):std::nullopt;index=found?static_cast<std::int16_t>(*found):none;pids.push_back(pid);
  }
  std::int32_t loaded=0;std::uint32_t sequence=0,shots=0,flags=0;
  if(!get(s,loaded)||!get(s,sequence)||!get(s,shots)||!get(s,flags)){cut(k);return;}
  if(version>=2&&!get(s,savedAmmo)){cut(k);return;}
  hazeAkimbo::SavedMagazine savedLeft;
  if(version>=3&&!get(s,savedLeft)){cut(k);return;}
  std::vector<std::pair<std::string,std::string>> savedLooks;   // v4
  if(version>=4){std::uint8_t m=0;if(!get(s,m)){cut(k);return;}
   for(std::uint8_t j=0;j<m;++j){std::pair<std::string,std::string> pr;for(auto* str:{&pr.first,&pr.second}){std::uint8_t len=0;if(!get(s,len)){cut(k);return;}str->assign(len,'\0');if(len&&s->ReadRecordData(str->data(),len)!=len){cut(k);return;}}savedLooks.push_back(std::move(pr));}}
  if(!id||id>maxInstances||!s->ResolveFormID(saved,resolved))continue;
  in.weapon=resolved;
  auto weapon=RE::TESForm::LookupByID(resolved);auto row=rowOf(weapon);
  if(!row){   // not registered this session - dormant, written back unchanged, never applied
   if(weapon&&dormant.size()<maxInstances){Dormant d;d.id=id;d.weapon=resolved;d.tier=tier;d.parts=std::move(pids);d.loaded=loaded;d.sequence=sequence;d.shots=shots;
    d.flags=flags;if(savedAmmo)s->ResolveFormID(savedAmmo,d.ammo);d.left=savedLeft;d.looks=std::move(savedLooks);dormant.push_back(std::move(d));
    nextId=std::max(nextId,id+1);
    SKSE::log::warn("Weapon mods: instance {} ({:08X} '{}') - the gun is not registered this session (pack text / registry); its modification is kept as saved, not applied",
     id,resolved,weapon->GetName()?weapon->GetName():"?");}
   continue;
  }
  {const auto* e=extOf(weapon);
   for(const auto& [pid,lid]:savedLooks){bool matched=false;
    if(e)for(std::size_t p=0;p<e->positions.size()&&p<in.looks.size();++p){
     if(e->positions[p].id!=pid)continue;
     for(std::size_t l=0;l<e->looks.size();++l)if(e->looks[l].list==e->positions[p].list&&e->looks[l].id==lid){in.looks[p]=static_cast<std::int16_t>(l);matched=true;}
    }
    if(!matched&&in.keptLooks.size()<64)in.keptLooks.emplace_back(pid,lid);   // pack absent / changed - kept for the next save, not applied
   }}
  if(savedAmmo&&s->ResolveFormID(savedAmmo,resolvedAmmo)){
   auto bound=RE::TESForm::LookupByID<RE::TESAmmo>(resolvedAmmo);
   const auto cls=hazeInstance::effectiveClass(modifiersOf(in).cls,gunRow(weapon,*row).cal);   // R5: the instance's ammunition class
   // A valid FormID alone is not sufficient: never restore the old count as a
   // different class or as normal ammo after its saved ammo no longer resolves.
   auto data=RE::TESDataHandler::GetSingleton();
   auto keyword=data?data->LookupForm<RE::BGSKeyword>(hazeAmmo::keyword(cls),"Haze_Arsenal.esp"):nullptr;
   auto standard=data?data->LookupForm<RE::TESAmmo>(hazeAmmo::standard(cls),"Haze_Arsenal.esp"):nullptr;
   auto silver=data?data->LookupForm<RE::TESAmmo>(hazeAmmo::silver(cls),"Haze_Arsenal.esp"):nullptr;
   if(bound&&(bound==standard||bound==silver)&&keyword&&bound->HasKeyword(keyword))in.ammo=resolvedAmmo;
  }
  if(version<2||!in.ammo)loaded=0;                          // no proven ammo type: never guess it
  in.mag.capacity=hazeMods::capacity(gunRow(weapon,*row).capacity,modifiersOf(in));
  in.mag.overflowLimit=overflowFor?overflowFor(weapon):0;  // F6: the ledger's perk allowance before restore
  in.mag.chamberLimit=in.leftMag.chamberLimit=chamberOf(weapon,*row);   // step 4c, before restore
  in.mag.restore(loaded,sequence,shots,(flags&1)!=0,(flags&2)!=0,(flags&4)!=0);in.mag.afterLoadOwed=in.mag.needsCycle&&(flags&8)!=0;
  // an empty pump keeps its saved stroke, as the shared pump load does (proven ammo only).
  if(const auto sg=shotgunOfGun(weapon,*row);in.ammo&&sg&&sg->action==hazeShotgun::ActionType::Pump)hazeMods::keepPumpObligation(in.mag,(flags&2)!=0,(flags&4)!=0);
  in.leftMag.capacity=in.mag.capacity;
  hazeAkimbo::restoreMagazine(in.leftMag,savedLeft,in.ammo&&hazeAkimbo::weapon(variants[*row].id));
  if(const auto* e=extOf(weapon);e&&e->hasDepends)   // G07-RAIL-01: an impossible saved combination is kept as saved (diagnosed only)
   for(std::size_t c=0;c<e->depends.size()&&c<in.looks.size();++c)if(in.looks[c]>=0&&!hazePack::allowedLook(*e,in.looks,c,in.looks[c]))
    SKSE::log::warn("Weapon mods: instance {} ({:08X}) {}={} is outside its parent's MODALLOW set - kept as saved, shown as installed",id,in.weapon,
     e->positions[c].id,e->looks[static_cast<std::size_t>(in.looks[c])].id);
  instances[id]=std::move(in);
  nextId=std::max(nextId,id+1);
 }
 SKSE::log::info("Weapon mods: loaded {} modified guns ({} kept dormant)",instances.size(),dormant.size());
}
}
