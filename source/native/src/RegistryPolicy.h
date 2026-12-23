#pragma once
#include "Variants.h"
#include "ReloadMechanism.h"
#include "ShotgunAudioPolicy.h"
#include "ShotgunFeedPolicy.h"
#include "GunTraits.h"
#include <array>
#include <cstdint>
#include <optional>

// keyword weapon registry, pure policy (no game types).
// The fixed variants table stays the source of truth: keywords are read ONCE at
// load (never on fire/hit) and every original row is identified by FormID.
// Each original WEAP carries the keywords keywordsOf(row) lists; extra weapons
// (HazeGun_Managed) name one original as their behaviour profile with
// HazeBase_<original>, and may only restate that profile's own dimension values.
namespace hazeRegistry {
inline constexpr std::size_t originals=variantDefaults.size();
inline constexpr std::size_t extraCapacity=64;              // fixed: never grows after load
inline constexpr std::size_t slots=originals+extraCapacity;
inline constexpr bool retired(unsigned local){return hazeGun::retired(local);}   // gun table status
// M4 Spec-Ops Suppressed, L118A2 Suppressed and UMP45 Suppressed are deleted
// from the ESP and replaced by the suppressor part. Their rows stay (HazeBase keyword numbering and serialized
// masks are positional; retired() above must not change), but they are never sold, given, modded or adopted.
inline constexpr bool removed(unsigned local){return hazeGun::removed(local);}

// KYWD records added to Haze_Arsenal.esp (local FormIDs). The caliber dimension
// reuses the existing ammo-class keywords HazeAmmoClass* (hazeAmmo::keyword, 0x2820+c),
// which the ESP already puts on every gun and Plugin.cpp adds to guns and ammo at load.
// HazeBase_ numbering continues in a second block once 0x3401..0x342F is full.
inline constexpr std::uint32_t kwBaseLast=0x342F,kwBaseExtraFirst=0x3480,kwBaseExtraLast=0x34EF;
inline constexpr std::uint32_t kwManaged=0x3400,kwBaseFirst=0x3401,kwClassFirst=0x3430,
 kwTriggerFirst=0x3440,kwActionFirst=0x3444,kwFeedFirst=0x3448,kwAnimFirst=0x3450,kwBoltAudio=0x3460,kwFireOnly=0x3461,
 kwScope=0x3462,kwLongGun=0x3463;
constexpr std::uint32_t caliberKeyword(unsigned c){return hazeAmmo::keyword(c);}
// Weapon slot arrays (Plugin.cpp guns): unused extra slots are nullptr, and an
// empty right hand is nullptr too, so only real weapons may ever match.
template<class T,std::size_t N,class U>
constexpr std::optional<std::size_t> slotOfEquipped(const std::array<T*,N>& slots,const U* equipped){
 if(!equipped)return std::nullopt;
 for(std::size_t i=0;i<N;++i)if(slots[i]&&slots[i]==equipped)return i;
 return std::nullopt;
}
template<class T,std::size_t N,class F>
constexpr void forEachWeapon(const std::array<T*,N>& slots,F&& f){for(auto w:slots)if(w)f(w);}
// HazeBase_ FormID of the n-th active registry row (0 = past both blocks).
constexpr std::uint32_t baseKeywordSlot(std::uint32_t n){
 constexpr std::uint32_t first=kwBaseLast-kwBaseFirst+1;
 return n<first?kwBaseFirst+n:n-first<=kwBaseExtraLast-kwBaseExtraFirst?kwBaseExtraFirst+(n-first):0;
}
inline constexpr std::size_t baseKeywordCapacity=(kwBaseLast-kwBaseFirst+1)+(kwBaseExtraLast-kwBaseExtraFirst+1);
static_assert(originals<=baseKeywordCapacity,"more registry rows than HazeBase_ keyword slots");
// HazeBase_<original>: active rows in table order, retired rows skipped.
constexpr std::uint32_t baseKeyword(std::size_t row){
 std::uint32_t n=0;
 for(std::size_t i=0;i<originals;++i){if(retired(variantDefaults[i].id))continue;if(i==row)return baseKeywordSlot(n);++n;}
 return 0;
}
enum class Trigger:std::uint8_t{automatic,semi};
enum class Action:std::uint8_t{selfLoading,bolt,pump};
enum class Feed:std::uint8_t{magazine,shellInsert,revolver};
enum class Anim:std::uint8_t{rifle,dmr,boltSniper,huntingRifle,mosin,pistol,revolver,shotgunMag,breakShotgun,m1014,pump870,m1887,count};
struct Dims{
 unsigned cls=6,caliber=6;Trigger trigger=Trigger::semi;Action action=Action::selfLoading;Feed feed=Feed::magazine;
 Anim anim=Anim::rifle;bool boltAudio=false,fireOnly=false,scope=false,longGun=false;
 bool operator==(const Dims&)const=default;
};
// Clip families verified against the installed OAR data (oar/OAR_REVIEW_KO.md).
// H1: the gun table names a clip family (index of Anim) or leaves it to the class.
static_assert(static_cast<int>(Anim::count)==12,"gun_table.json anim names follow this enum order");
constexpr Anim animOf(unsigned local,unsigned cal){
 switch(const int a=hazeGun::of(local).anim;a){
  case -1:return cal==2?Anim::pistol:cal==3?Anim::dmr:Anim::rifle;
  default:return static_cast<Anim>(a);
 }
}
// The values the existing code derives today for an original row.
constexpr Dims defaults(const Variant& v){
 Dims d;d.cls=v.cal;d.caliber=v.cal;
 const auto sg=hazeShotgun::specification(v.id);
 d.trigger=(sg?hazeShotgun::automaticAction(sg):v.mode==ufg::FireMode::automatic)?Trigger::automatic:Trigger::semi;
 d.action=v.mode==ufg::FireMode::bolt?Action::bolt:hazeShotgun::isPump(v.id)?Action::pump:Action::selfLoading;
 d.feed=ufg::revolver(v.id)?Feed::revolver:ufg::individualRounds(v.id)?Feed::shellInsert:Feed::magazine;
 d.anim=animOf(v.id,v.cal);
 d.boltAudio=hazeGun::of(v.id).boltAudio;
 d.fireOnly=hazeShotgunAudio::fireOnly(v.id);
 d.scope=v.cal==4&&v.mode==ufg::FireMode::bolt&&!retired(v.id);
 d.longGun=v.cal!=2;
 return d;
}
// Local keyword FormIDs an ORIGINAL row's WEAP record carries (ESP builder input).
struct KeywordList{std::array<std::uint32_t,12> ids{};std::size_t count=0;};
constexpr KeywordList keywordsOf(std::size_t row){
 KeywordList k;if(row>=originals||retired(variantDefaults[row].id))return k;
 const auto d=defaults(variantDefaults[row]);
 auto add=[&](std::uint32_t id){k.ids[k.count++]=id;};
 add(baseKeyword(row));add(kwClassFirst+d.cls);add(caliberKeyword(d.caliber));
 add(kwTriggerFirst+static_cast<unsigned>(d.trigger));add(kwActionFirst+static_cast<unsigned>(d.action));
 add(kwFeedFirst+static_cast<unsigned>(d.feed));add(kwAnimFirst+static_cast<unsigned>(d.anim));
 if(d.boltAudio)add(kwBoltAudio);if(d.fireOnly)add(kwFireOnly);if(d.scope)add(kwScope);if(d.longGun)add(kwLongGun);
 return k;
}
// Keywords a weapon carries, already resolved to dimension values.
// nullopt = keyword absent; `conflict` = two keywords of the same dimension.
struct Tags{
 bool managed=false;int profiles=0;unsigned profile=0;   // profile = variants index
 std::optional<unsigned> cls,caliber;std::optional<Trigger> trigger;std::optional<Action> action;
 std::optional<Feed> feed;std::optional<Anim> anim;
 bool boltAudio=false,fireOnly=false,scope=false,longGun=false; // flag keywords present
 bool conflict=false;
 bool sameWeaponType=true;                               // engine weapon type equals the profile's
 bool isOriginal=false;                                   // one of the 46 original forms
};
enum class Reject:std::uint8_t{none,notManaged,original,profileCount,retiredProfile,weaponType,conflict,overrideUnsupported,capacity};
constexpr const char* text(Reject r){
 switch(r){
  case Reject::none:return "ok";case Reject::notManaged:return "no HazeGun_Managed";case Reject::original:return "original form";
  case Reject::profileCount:return "needs exactly one HazeBase keyword";case Reject::retiredProfile:return "retired profile";
  case Reject::weaponType:return "weapon type differs from profile";case Reject::conflict:return "two keywords in one dimension";
  case Reject::overrideUnsupported:return "dimension override not supported yet";case Reject::capacity:return "registry full";
 }
 return "?";
}
constexpr bool overrides(const Tags& t,const Dims& d){
 return (t.cls&&*t.cls!=d.cls)||(t.caliber&&*t.caliber!=d.caliber)||(t.trigger&&*t.trigger!=d.trigger)||(t.action&&*t.action!=d.action)||
        (t.feed&&*t.feed!=d.feed)||(t.anim&&*t.anim!=d.anim)||(t.boltAudio&&!d.boltAudio)||(t.fireOnly&&!d.fireOnly)||
        (t.scope&&!d.scope)||(t.longGun&&!d.longGun);
}
constexpr Reject validate(const Tags& t,std::size_t registered){
 if(!t.managed)return Reject::notManaged;
 if(t.isOriginal)return Reject::original;
 if(t.profiles!=1||t.profile>=originals)return Reject::profileCount;
 const auto& v=variantDefaults[t.profile];
 if(retired(v.id)||removed(v.id))return Reject::retiredProfile;
 if(!t.sameWeaponType)return Reject::weaponType;
 if(t.conflict)return Reject::conflict;
 if(overrides(t,defaults(v)))return Reject::overrideUnsupported;
 if(registered>=extraCapacity)return Reject::capacity;
 return Reject::none;
}
// Load-time check of an ORIGINAL weapon's keywords (log only: the fixed row is
// used either way). Missing/extra/different keywords mean a stale or foreign
// override of the WEAP record, e.g. an automatic patch made before this update.
enum class Mismatch:std::uint8_t{none,managed,profile,conflict,dimension};
constexpr const char* text(Mismatch m){
 switch(m){
  case Mismatch::none:return "ok";case Mismatch::managed:return "original carries HazeGun_Managed";
  case Mismatch::profile:return "HazeBase keyword missing or wrong";case Mismatch::conflict:return "two keywords in one dimension";
  case Mismatch::dimension:return "dimension keyword missing or different";
 }
 return "?";
}
constexpr Mismatch checkOriginal(const Tags& t,std::size_t row){
 if(t.managed)return Mismatch::managed;
 if(t.profiles!=1||t.profile!=row)return Mismatch::profile;
 if(t.conflict)return Mismatch::conflict;
 const auto d=defaults(variantDefaults[row]);
 const bool same=t.cls==d.cls&&t.caliber==d.caliber&&t.trigger==d.trigger&&t.action==d.action&&t.feed==d.feed&&t.anim==d.anim&&
  t.boltAudio==d.boltAudio&&t.fireOnly==d.fireOnly&&t.scope==d.scope&&t.longGun==d.longGun;
 return same?Mismatch::none:Mismatch::dimension;
}
}
