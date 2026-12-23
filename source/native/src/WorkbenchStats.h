#pragma once
#include "../../shared/HazeText.h"
#include "WorkbenchStatsPolicy.h"
#include "Ballistics.h"
#include "AdsPerks.h"
#include "ReloadMechanism.h"
#include <iomanip>
#include <locale>
#include <sstream>
#include <string>

// Snapshot only when ModUI pushes a state on its main-thread task queue. No
// extra hooks, frame polling, inventory/actor scans, file reads or saved state.
// All numbers are Haze's configured standing/stationary baseline, not an
// estimate of health loss against a particular target or of external buffs.
namespace hazeWorkbenchStats {
inline std::string escape(std::string_view s){
 std::string out;out.reserve(s.size());
 for(unsigned char c:s){if(c=='"'||c=='\\'){out+='\\';out+=static_cast<char>(c);}else if(c<0x20){char b[8];std::snprintf(b,sizeof b,"\\u%04x",c);out+=b;}else out+=static_cast<char>(c);}
 return out;
}
inline std::string number(double value,int places=2){
 if(!std::isfinite(value))return "—";
 // Avoid an unhelpful '-0' after applying a small negative delta.
 if(std::abs(value)<.5*std::pow(10.,-places))value=0;
 std::ostringstream out;out.imbue(std::locale::classic());out<<std::fixed<<std::setprecision(places)<<value;
 auto s=out.str();if(places){while(!s.empty()&&s.back()=='0')s.pop_back();if(!s.empty()&&s.back()=='.')s.pop_back();}
 return s;
}
inline std::string pair(double first,double second,std::string_view unit={}){
 return number(first)+" / "+number(second)+std::string(unit);
}
// "+0.3" / "-0.3" / "0" at the precision the row displays.
inline std::string signedNumber(double value,int places=2){
 const auto s=number(value,places);return s!="0"&&s!="—"&&value>0?"+"+s:s;
}
inline bool differs(double now,double base,int places=2){return number(now,places)!=number(base,places);}
inline std::string delta(double now,double base,int places=2){return differs(now,base,places)?signedNumber(now-base,places):std::string{};}
inline std::string pairDelta(double a,double baseA,double b,double baseB,int places=2){
 return differs(a,baseA,places)||differs(b,baseB,places)?signedNumber(a-baseA,places)+" / "+signedNumber(b-baseB,places):std::string{};
}

// the constant (non-proc) perk terms the shot path applies to this gun. Every
// term is neutral when the Marksmanship module is off or the gun has no perk class.
struct PerkTerms{
 float damage=0;                       // summed passive damage bonus (fraction)
 hazeSkill::SpreadPerks spread{};      // permanent layers only (live=false)
 float recoil=1,adsMove=1,zoom=0,pelletSpread=1;
 unsigned pellets=0;
};
inline PerkTerms perkTerms(RE::TESObjectWEAP* weapon,const Variant& v,RE::TESAmmo* ammo){
 PerkTerms t;
 if(!hazeSkill::enabled()||hazeSkill::type(weapon)==hazeSkill::WeaponClass::none)return t;
 // These are the non-proc terms of Runtime::hit. Silver ammunition is a
 // property of the selected cartridge, unlike a target or first/last-hit test.
 // Gun Mastery growth (Marksmanship level x MCM rate) and Weapon Case +30%.
 t.damage=hazeSkill::value(3,hazePerkValues::p3_damage)+haze::marksmanship::masteryGrowth(hazeSkill::rank(3),hazeSkill::level->value,hazeSkill::growthPerLevel.load())+(hazeSkill::rank(56)?.3f:0.f);
 const auto identity=ammo?ballistics::ammoIdentities.find(ammo):ballistics::ammoIdentities.end();
 if(v.cal==2&&identity!=ballistics::ammoIdentities.end()&&identity->second.silver)t.damage+=hazeSkill::value(113,hazePerkValues::p113_silverDamage);
 // Permanent spread perks only (live=false): no stance, hit, power or Desperado window.
 t.spread=hazeSkill::spreadPerks(weapon,false,false);
 if(v.cal==0)t.recoil=1.f-hazeSkill::value(4,hazePerkValues::p4_recoil);
 if(v.cal==1)t.adsMove=1.f-hazeSkill::value(6,hazePerkValues::p6_movement);
 t.zoom=hazeADS::perks::zoomBonus(v.cal);
 t.pellets=hazeSkill::extraShotgunPellets();
 t.pelletSpread=hazeSkill::pelletSpread(weapon);
 return t;
}

// One full set of displayed figures. The base set uses neutral modifiers and neutral perk
// terms through the very same formulas, so a row's change is exactly what parts, the tier
// and constant perks add on this gun.
struct Figures{
 std::optional<double> damage,rpm;int capacity=1;
 bool tuned=false;double recoil=0,recoilH=0;std::optional<Spread> hip,ads;   // horizontal
 double zoom=1;Movement speed;unsigned pellets=0;double pelletH=0,pelletV=0;
};
inline Figures figures(RE::TESObjectWEAP* weapon,RE::TESAmmo* ammo,double automaticRPM,const Variant& v,const hazeShotgun::ShotgunSpec* sg,
                       const hazeMods::Modifiers& parts,const PerkTerms& perk){
 Figures f;
 if(ammo)if(auto d=damage(static_cast<float>(weapon->GetAttackDamage()),ammo->GetRuntimeData().data.damage,parts,perk.damage))f.damage=d->total;
 {const auto slot=hazeRegistry::slotOf(weapon);f.rpm=rate(v,automaticRPM,parts,slot&&hazePacks::leverShotgun(*slot)?nullptr:sg);}   // lever shotgun = its mode
 f.capacity=hazeMods::capacity(v.capacity,parts);
 const auto tune=ballistics::tuning.find(weapon);
 if(tune!=ballistics::tuning.end()){
  f.tuned=true;auto g=modifiedTuning(tune->second,parts);
  f.recoil=combat::recoilEnabled?g.recoil*perk.recoil*parts.multiplier(hazeMods::Field::recoil)*mcm::recoilScale.load():0;
  f.recoilH=combat::recoilEnabled?g.horizontal*perk.recoil*parts.horizontalRecoil()*mcm::recoilScale.load():0;
  g.spread*=perk.spread.base;g.maximum*=perk.spread.maximum;g.recovery*=perk.spread.recovery;
  const float scale=mcm::spreadScale.load();
  f.hip=spread(g,1.f,1.f,scale);
  // Match Ballistics::launch's per-weapon fallback rule exactly: only an
  // absent explicit sniper factor defaults to zero, not every sniper value.
  const bool sniper=ballistics::snipers.contains(weapon);   // pack STAT / base gun row (ballistics::adsBaseScale)
  const float bs=ballistics::adsBaseScale(weapon,sniper)*perk.spread.adsBase;
  const float ms=ballistics::adsMaxScale(weapon,sniper)*parts.multiplier(hazeMods::Field::adsMaxSpread)*perk.spread.adsMaximum;
  f.ads=spread(g,bs,ms,scale);
 }
 // Share the camera's effective held-instance zoom. Turning the scope HUD off
 // changes only the overlay; it does not change this magnification.
 f.zoom=hazeADS::totalZoom(hazeMods::adsMagnification(ballistics::adsZoomOf(weapon,v.id),parts),perk.zoom);   // pack STAT
 f.speed=movement(parts,hazeSkill::movement::adsInstalled?hazeADS::movementReduction.load()*perk.adsMove:0.f,hazeModRuntime::equipMoveOf(weapon));
 if(sg){
  f.pellets=hazeShotgun::effectivePellets(sg->pellets,perk.pellets);
  const float pelletScale=mcm::spreadScale.load()*perk.pelletSpread;
  f.pelletH=sg->spreadHorizontal.value*pelletScale*parts.multiplier(hazeMods::Field::pelletH);
  f.pelletV=sg->spreadVertical.value*pelletScale*parts.multiplier(hazeMods::Field::pelletV);
 }
 return f;
}

// ---- active bonus list ----------------------------------------
// Pure gun-stat effects only: no procs, windows, special abilities or flags.
inline const char* fieldLabel(hazeMods::Field f){
 using hazeMods::Field;
 switch(f){
  case Field::damage:return HZT("피해");case Field::recoil:return HZT("세로반동");case Field::recoilHorizontal:return HZT("가로반동"); case Field::maxSpread:return HZT("일반 퍼짐 최대");case Field::bloom:return HZT("발당 누적 퍼짐");
  case Field::pelletH:return HZT("펠릿 퍼짐 좌우");case Field::pelletV:return HZT("펠릿 퍼짐 상하");case Field::capacity:return HZT("장탄수");case Field::rpm:return "RPM";
  case Field::adsMaxSpread:return HZT("정조준 퍼짐 최대");case Field::moveSpeed:return HZT("이동 속도");case Field::adsMoveSpeed:return HZT("정조준 이동 속도");
  case Field::adsZoom:return HZT("정조준 확대");case Field::spread:return HZT("일반 퍼짐 기본");case Field::recovery:return HZT("퍼짐 회복");case Field::criticalBase:return HZT("치명타 기본 피해");
  case Field::action:return HZT("사격 방식");case Field::cls:return HZT("총기군");case Field::rate:return HZT("연사 배율");case Field::semiInterval:return HZT("최소 사격 간격");   // R2
  case Field::falloffStart:return HZT("감쇠 시작 거리");case Field::falloffEnd:return HZT("감쇠 끝 거리");case Field::falloffMin:return HZT("감쇠 최소 배율");case Field::pelletDamage:return HZT("펠릿 피해");
  case Field::selector:return HZT("조정간");
  case Field::chargeInReload:return HZT("빈 장전 손잡이 생략");
  case Field::fo4MagazineMotion:return HZT("원작 탄창 동작(1인칭)");
  case Field::chargeAfterReload:return HZT("빈 장전 뒤 노리쇠 당김");
  case Field::projectileSpeed:return HZT("탄속");
  case Field::adsStamina:return HZT("정조준 스태미나 소모");
  case Field::spinup:return HZT("총열 가속");
  case Field::pose:return HZT("자세");
  case Field::ammo:return HZT("탄약");
  case Field::muzzleFlash:return HZT("총구 화염");
  default:return "";
 }
}
struct EffectGroup{std::string source;std::vector<std::pair<std::string,std::string>> items;};
// (P2): a short effect line for the Y menu - "일반 퍼짐 최대 -5%, 이동 속도 +4%" (pct / add fields summed per
// field and operator; fixed values, flags and the instance fields are left out).
inline std::string effectText(const std::vector<hazeMods::Effect>& effects){
 std::vector<std::pair<std::pair<hazeMods::Field,hazeMods::Op>,double>> net;
 for(const auto& e:effects){
  if((e.op!=hazeMods::Op::pct&&e.op!=hazeMods::Op::add)||hazeMods::instanceField(e.field)||!std::isfinite(e.value))continue;
  auto it=std::find_if(net.begin(),net.end(),[&](const auto& n){return n.first.first==e.field&&n.first.second==e.op;});
  if(it==net.end())net.push_back({{e.field,e.op},e.value});else it->second+=e.value;
 }
 std::string out;
 for(const auto& [k,v]:net){const auto label=fieldLabel(k.first);if(!*label)continue;
  const std::string value=k.second==hazeMods::Op::pct?signedNumber(v,1)+"%":k.first==hazeMods::Field::adsZoom?signedNumber(v,2)+HZT("배"):signedNumber(v,0)+HZT("발");
  if(value=="0%"||value=="0"||value.rfind("0",0)==0)continue;
  out+=(out.empty()?"":", ")+std::string(label)+" "+value;}
 return out;
}
// what the laser adds while on - the first installed laser-kind look, without its always-on fields.
inline std::string laserOnText(const RE::TESForm* weapon,const std::array<std::int16_t,hazePack::maxExtPositions>& looks,const hazeMods::Loadout& loadout={}){
 const auto* e=hazeModRuntime::extOf(weapon);if(!e)return {};
 for(std::size_t p=0;p<e->positions.size()&&p<looks.size();++p){const auto li=looks[p];
  if(li<0||static_cast<std::size_t>(li)>=e->looks.size())continue;
  const auto& l=e->looks[static_cast<std::size_t>(li)];if(!hazePack::laserGated(l))continue;
  std::vector<hazeMods::Effect> v;   // R1: the effects at the instance's tier (MODTIERVALUE)
  for(const auto& x:hazePack::lookEffects(*e,hazePack::EffectLook{p,static_cast<int>(li),true,false},hazeModRuntime::lookTier(weapon,loadout)))if(!hazePack::alwaysOn(x))v.push_back(x);
  return effectText(v);}
 return {};
}
// (P3): the effects of the CURRENT state of the bipod (kind 0) / stock (1) - the first fold look of that
// kind (installed, else MODDEFAULT; as foldStateEffects), per condition; empty when that state has none.
inline std::string foldStateText(const RE::TESForm* weapon,const std::array<std::int16_t,hazePack::maxExtPositions>& looks,unsigned kind,bool foldedNow){
 const auto* e=hazeModRuntime::extOf(weapon);if(!e)return {};
 const hazePack::Fold* f=nullptr;
 for(std::size_t p=0;p<e->positions.size()&&!f;++p){const int li=hazePack::foldLookAt(*e,looks,p);
  if(li>=0&&e->looks[static_cast<std::size_t>(li)].fold&&e->looks[static_cast<std::size_t>(li)].fold->kind==kind)f=&*e->looks[static_cast<std::size_t>(li)].fold;}
 if(!f)return {};
 std::string out;
 for(int cond=0;cond<3;++cond){
  std::vector<hazeMods::Effect> v;
  for(const auto& x:f->effects){const int c=x.crouchStill?1:x.notCrouchStill?2:0;if(c!=cond)continue;
   if(x.folded==foldedNow)v.push_back(x.effect);}   // the current state's own effects
  const auto t=effectText(v);if(t.empty())continue;
  out+=(out.empty()?"":" / ")+std::string(cond==1?HZT("앉아 정지 1초 뒤: "):cond==2?HZT("양각대 효과가 없을 때: "):"")+t;}
 return out.empty()?out:HZT("적용 중: ")+out;
}
inline std::string percent(double fraction){return signedNumber(fraction*100.,1)+"%";}
inline void addPercent(EffectGroup& g,std::string label,double fraction){if(differs(fraction*100.,0,1))g.items.emplace_back(std::move(label),percent(fraction));}
// The in-game perk name of the owned rank, else the first rank's, else a fallback.
inline std::string perkName(unsigned id,const char* fallback){
 if(id<hazeSkill::forms.size()){
  const auto r=hazeSkill::rank(id);
  for(auto perk:{r?hazeSkill::forms[id][std::min(r,5u)-1]:nullptr,hazeSkill::forms[id][0]})
   if(perk&&perk->GetName()&&*perk->GetName())return perk->GetName();
 }
 return fallback;
}
inline std::vector<EffectGroup> effects(RE::TESObjectWEAP* weapon,RE::TESAmmo* ammo,std::size_t row,const Variant& v,const hazeShotgun::ShotgunSpec* sg,const PerkTerms& perk,
                                         const hazeMods::Loadout& loadout){
 std::vector<EffectGroup> out;
 const auto& c=hazeModRuntime::catalog;
 if(c.valid()){
  // Tier: the absolute target/base factors of the tier the instance is at. A tier sets the
  // WEAP damage; ammunition keeps its own, so show the change of weapon+ammo damage.
  const auto tv=hazeModRuntime::tiersOf(weapon,row);   // pack TIER
  if(tv.steps&&loadout.tier&&loadout.tier>tv.base&&loadout.tier<=hazeMods::maxTier){
   EffectGroup g{HZT("강화 T")+std::to_string(tv.base)+" → T"+std::to_string(loadout.tier),{}};
   const auto& step=(*tv.steps)[loadout.tier];
   for(std::size_t i=0;i<hazeMods::fieldCount;++i){
    if(!step.has[i])continue;
    const auto f=static_cast<hazeMods::Field>(i);double fraction=step.factor[i]-1.;
    if(f==hazeMods::Field::damage&&ammo){
     const double w=weapon->GetAttackDamage(),a=ammo->GetRuntimeData().data.damage;
     if(w>0&&a>=0)fraction=(w*step.factor[i]+a)/(w+a)-1.;
    }
    if((f==hazeMods::Field::pelletH||f==hazeMods::Field::pelletV)&&!sg)continue;
    addPercent(g,fieldLabel(f),fraction);
   }
   if(!g.items.empty())out.push_back(std::move(g));
  }
  // Parts that actually contribute (an unusable or disallowed part stays installed but inert).
  const auto active=hazeMods::effective(c,loadout,row);
  const auto group=[&](std::string source,const std::vector<hazeMods::Effect>& effects){
   EffectGroup g{std::move(source),{}};
   for(const auto& e:effects){
    if(hazeMods::instanceField(e.field)&&e.op!=hazeMods::Op::pct){   // R2: action / class / interval / falloff minimum
     const auto i=static_cast<std::size_t>(e.value);   // literal HZT keys (the text table is collected from literals)
     const char* actionText=i==0?HZT("자동"):i==1?HZT("반자동"):i==2?HZT("펌프"):nullptr;
     const char* classText=i==0?HZT("돌격소총"):i==1?HZT("기관단총"):i==2?HZT("권총"):i==3?HZT("지정사수소총"):i==4?HZT("저격소총"):i==5?HZT("산탄총"):nullptr;
     if(e.field==hazeMods::Field::action&&actionText)g.items.emplace_back(fieldLabel(e.field),actionText);
     else if(e.field==hazeMods::Field::cls&&classText)g.items.emplace_back(fieldLabel(e.field),classText);
     else if(e.field==hazeMods::Field::ammo&&classText)g.items.emplace_back(fieldLabel(e.field),classText);
     else if(e.field==hazeMods::Field::rate)g.items.emplace_back(fieldLabel(e.field),"x"+number(e.value));
     else if(e.field==hazeMods::Field::semiInterval)g.items.emplace_back(fieldLabel(e.field),number(e.value)+HZT("초"));
     else if(e.field==hazeMods::Field::falloffMin&&e.value)g.items.emplace_back(fieldLabel(e.field),signedNumber(e.value,2));
     else if(e.field==hazeMods::Field::spinup)g.items.emplace_back(fieldLabel(e.field),e.value>0?number(e.value)+HZT("초"):HZT("없음"));
     else if(e.field==hazeMods::Field::pose)g.items.emplace_back(fieldLabel(e.field),HZT("장총"));   // pose long
     else if(e.field==hazeMods::Field::selector){   // "안전 · 반자동 · 자동"
      std::string list=HZT("안전");
      for(unsigned c=static_cast<unsigned>(e.value);c%4;c/=4){const auto m=c%4-1;list+=" · ";list+=m==0?HZT("자동"):m==1?HZT("반자동"):HZT("펌프");}
      g.items.emplace_back(fieldLabel(e.field),list);
     }
     continue;
    }
    switch(e.op){
     case hazeMods::Op::pct:addPercent(g,fieldLabel(e.field),e.value/100.);break;
     case hazeMods::Op::add:if(e.value)g.items.emplace_back(fieldLabel(e.field),e.field==hazeMods::Field::adsZoom?signedNumber(e.value,2)+HZT("배"):signedNumber(e.value,0)+HZT("발"));break;
     case hazeMods::Op::set:g.items.emplace_back(fieldLabel(e.field),number(e.value)+HZT("배 고정"));break;
     case hazeMods::Op::flag:if(e.field==hazeMods::Field::silent)g.items.emplace_back(HZT("소음 사격"),HZT("적용"));
      else if(e.field==hazeMods::Field::speedLoader)g.items.emplace_back(HZT("빈 실린더 재장전"),HZT("한 번에"));break;   // scope overlay is a feature, not a stat
    }
   }
   if(!g.items.empty())out.push_back(std::move(g));
  };
  for(auto index:active.parts){
   if(index==hazeMods::none)continue;
   const auto& part=c.parts[static_cast<std::size_t>(index)];
   group(part.name,part.effects);
  }
  // the installed FO4 looks of a pack gun (MODSTYLE), "<position> · <look>".
  // the modifiersOf rules; the MODDEFAULT looks too (an unmodified gun = the published probe).
  if(const auto* ext=hazeModRuntime::extOf(weapon))if(const auto a=std::atomic_load(&hazeModRuntime::published);a&&(a->weapon==weapon->GetFormID()||a->probe==weapon->GetFormID()))
   {const auto tier=hazeModRuntime::lookTier(weapon,a->loadout);   // the MODTIERVALUE of the current tier (a probe = base tier)
   for(const auto& x:hazePack::effectLooks(*ext,a->looks,a->laser)){const auto& look=ext->looks[static_cast<std::size_t>(x.look)];
    group(ext->positions[x.position].name+" · "+look.name,hazePack::lookEffects(*ext,x,tier));}}   // an off laser = its move_speed
 }
 // Constant perks (the same terms as PerkTerms, split by the perk that grants them).
 if(!hazeSkill::enabled()||hazeSkill::type(weapon)==hazeSkill::WeaponClass::none)return out;
 auto perkGroup=[&](unsigned id,const char* fallback,auto fill){
  EffectGroup g{HZT("퍽 · ")+perkName(id,fallback),{}};fill(g);if(!g.items.empty())out.push_back(std::move(g));
 };
 perkGroup(3,HZT("총기 숙련"),[&](EffectGroup& g){
  addPercent(g,HZT("피해"),hazeSkill::value(3,hazePerkValues::p3_damage));
  addPercent(g,HZT("피해 (레벨 성장)"),haze::marksmanship::masteryGrowth(hazeSkill::rank(3),hazeSkill::level->value,hazeSkill::growthPerLevel.load()));
 });
 if(hazeSkill::rank(56))perkGroup(56,HZT("웨폰 케이스"),[&](EffectGroup& g){addPercent(g,HZT("피해"),.3);});
 const auto identity=ammo?ballistics::ammoIdentities.find(ammo):ballistics::ammoIdentities.end();
 if(v.cal==2&&identity!=ballistics::ammoIdentities.end()&&identity->second.silver)
  perkGroup(113,HZT("블레이드"),[&](EffectGroup& g){addPercent(g,HZT("피해"),hazeSkill::value(113,hazePerkValues::p113_silverDamage));});
 const auto cls=hazeSkill::type(weapon);
 if(cls==hazeSkill::WeaponClass::assault||v.cal==0)perkGroup(4,HZT("돌격소총 숙련"),[&](EffectGroup& g){
  if(v.cal==0)addPercent(g,HZT("반동"),perk.recoil-1.f);
  if(cls==hazeSkill::WeaponClass::assault){
   const auto m=haze::marksmanship::assaultMasterySpread(hazeSkill::rank(4));
   addPercent(g,HZT("일반 퍼짐 기본"),m.base-1.f);addPercent(g,HZT("일반 퍼짐 최대"),m.maximum-1.f);
  }
 });
 if(cls==hazeSkill::WeaponClass::assault)perkGroup(hazeSkill::steadyAim,HZT("견고한 자세"),[&](EffectGroup& g){
  addPercent(g,HZT("정조준 퍼짐 기본·최대"),-hazeSkill::value(hazeSkill::steadyAim,hazePerkValues::p33_adsSpread));
 });
 if(cls==hazeSkill::WeaponClass::dmr)perkGroup(133,HZT("호흡 정리"),[&](EffectGroup& g){
  addPercent(g,HZT("정조준 퍼짐 기본·최대"),-hazeSkill::value(133,hazePerkValues::p133_adsSpread));
 });
 if(v.cal==1&&hazeSkill::movement::adsInstalled)perkGroup(6,HZT("기관단총 숙련"),[&](EffectGroup& g){
  addPercent(g,HZT("정조준 이동 감속"),perk.adsMove-1.f);
 });
 if(perk.zoom>0)perkGroup(v.cal==3?147:151,HZT("확대 퍽"),[&](EffectGroup& g){g.items.emplace_back(HZT("정조준 확대"),"+"+number(perk.zoom)+HZT("배"));});
 if(sg){
  perkGroup(haze::marksmanship::shotgun::mastery,HZT("샷건 숙련"),[&](EffectGroup& g){addPercent(g,HZT("펠릿 퍼짐 좌우·상하"),perk.pelletSpread-1.f);});
  if(perk.pellets)perkGroup(haze::marksmanship::shotgun::heavyPayload,HZT("헤비 페이로드"),[&](EffectGroup& g){g.items.emplace_back(HZT("펠릿 수"),"+"+std::to_string(perk.pellets)+HZT("개"));});
 }
 return out;
}

// preview (follow-up 3): the values with the option under the cursor, the change against the current instance (no effect list).
inline std::string snapshot(RE::TESObjectWEAP* weapon,RE::TESAmmo* ammo,double automaticRPM,const hazeModRuntime::Preview* preview=nullptr){
 const auto row=hazeRegistry::profileOf(weapon);
 if(!weapon||!row)return HZT("{\"rows\":[],\"effects\":[],\"note\":\"총기를 먼저 선택하세요\"}");
 const auto& v=hazeModRuntime::gunRow(weapon,*row);   // (review A M1): a pack gun's own capacity / RPM
 const auto parts=preview?preview->after:hazeModRuntime::workbenchMods(weapon);   // without the crouch_still brace
 const auto sg=ballistics::shotgunSpec(weapon);
 // Read the instance before the perk lock: never take the mod lock while holding hazeSkill::mutex.
 const auto loadout=hazeModRuntime::loadoutOfEquipped();
 std::scoped_lock skillGuard(hazeSkill::mutex);
 const auto perk=perkTerms(weapon,v,ammo);
 const auto now=figures(weapon,ammo,automaticRPM,v,sg,parts,perk);
 const auto base=preview?figures(weapon,ammo,automaticRPM,v,sg,preview->current,perk):figures(weapon,ammo,automaticRPM,v,sg,hazeMods::Modifiers{},PerkTerms{});
 std::string json="{\"art\":\""+std::string(hazeGun::akimbo(v.id)?"akimbo":ufg::revolver(v.id)?"revolver":hazeGun::machineGun(v.id)?"machinegun":"")+"\",\"rows\":[";bool first=true;
 auto add=[&](std::string_view label,std::string_view value,std::string_view change={}){
  json+=std::string(first?"":",")+"{\"label\":\""+escape(label)+"\",\"value\":\""+escape(value)+"\",\"delta\":\""+escape(change)+"\"}";first=false;
 };
 add(sg?HZT("피해 (펠릿당)"):HZT("피해"),now.damage?number(*now.damage):"—",now.damage&&base.damage?delta(*now.damage,*base.damage):"");
 add("RPM",now.rpm?number(*now.rpm,1):"—",now.rpm&&base.rpm?delta(*now.rpm,*base.rpm,1):"");
 add(HZT("장탄수"),std::to_string(now.capacity)+HZT("발"),delta(now.capacity,base.capacity,0));
 if(now.tuned){
  add(HZT("세로반동"),number(now.recoil)+"°",delta(now.recoil,base.recoil));
  add(HZT("가로반동"),number(now.recoilH)+"°",delta(now.recoilH,base.recoilH));
  const auto &h=now.hip,&hb=base.hip,&a=now.ads,&ab=base.ads;
  add(HZT("일반 퍼짐 · 기본 / 최대"),h?pair(h->base,h->maximum,"°"):"—",h&&hb?pairDelta(h->base,hb->base,h->maximum,hb->maximum):"");
  add(HZT("정조준 퍼짐 · 기본 / 최대"),a?pair(a->base,a->maximum,"°"):"—",a&&ab?pairDelta(a->base,ab->base,a->maximum,ab->maximum):"");
  add(HZT("발당 누적 퍼짐"),h?number(h->bloom)+"°":"—",h&&hb?delta(h->bloom,hb->bloom):"");
  add(HZT("퍼짐 회복"),h?number(h->recovery)+HZT("°/초"):"—",h&&hb?delta(h->recovery,hb->recovery):"");
 }else{
  for(auto label:{HZT("반동"),HZT("일반 퍼짐 · 기본 / 최대"),HZT("정조준 퍼짐 · 기본 / 최대"),HZT("발당 누적 퍼짐"),HZT("퍼짐 회복")})add(label,"—");
 }
 add(HZT("정조준 확대"),number(now.zoom)+HZT("배"),delta(now.zoom,base.zoom));
 add(HZT("이동 속도 · 일반 / 정조준"),pair(now.speed.normal,now.speed.aimed,"%"),pairDelta(now.speed.normal,base.speed.normal,now.speed.aimed,base.speed.aimed));
 // R7 (phase 4): action, effective class, ammunition, distance falloff - the held instance against the gun's own.
 bool classChanged=false;
 {
  const auto& own=hazeModRuntime::gunRow(weapon,*row);   // the pack row of a pack gun (its mode / ammunition), else the core row
  const auto slot=hazeRegistry::slotOf(weapon);
  const unsigned ownClass=slot?hazePacks::classOf(*slot,own.cal):own.cal,ownAmmo=own.cal;
  const unsigned effClass=hazeInstance::effectiveClass(parts.cls,ownClass),effAmmo=hazeInstance::effectiveClass(parts.cls,ownAmmo);
  classChanged=hazeInstance::classChanged(parts.cls,ownClass);
  const bool bolt=own.mode==ufg::FireMode::bolt;
  const bool leverShotgun=slot&&hazePacks::leverShotgun(*slot);   // the gun's lever / bolt action
  const unsigned nativeAction=sg&&!leverShotgun?(sg->action==hazeShotgun::ActionType::Pump?2u:sg->action==hazeShotgun::ActionType::SemiAutomatic?1u:0u):bolt?3u:own.mode==ufg::FireMode::automatic?0u:1u;
  const auto usable=hazeMods::usableAction(parts,bolt,sg!=nullptr);const unsigned action=usable?*usable:nativeAction;
  auto actionText=[](unsigned a)->std::string{return a==0?HZT("자동"):a==1?HZT("반자동"):a==2?HZT("펌프"):HZT("볼트");};
  auto classText=[](unsigned c)->std::string{return c==0?HZT("돌격소총"):c==1?HZT("기관단총"):c==2?HZT("권총"):c==3?HZT("지정사수소총"):c==4?HZT("저격소총"):HZT("산탄총");};
  auto ammoText=[](unsigned c)->std::string{
   auto d=RE::TESDataHandler::GetSingleton();auto a=d&&c<hazeAmmo::count?d->LookupForm<RE::TESAmmo>(hazeAmmo::standard(c),"Haze_Arsenal.esp"):nullptr;
   return a&&a->GetName()&&*a->GetName()?std::string(a->GetName()):std::string("—");};
  auto was=[](const std::string& now,const std::string& before){return now==before?std::string{}:std::string(HZT("원래 "))+before;};
  add(HZT("사격 방식"),actionText(action),was(actionText(action),actionText(nativeAction)));
  add(HZT("총기군"),classText(effClass),was(classText(effClass),classText(ownClass)));
  add(HZT("탄종"),ammoText(effAmmo),was(ammoText(effAmmo),ammoText(ownAmmo)));
  // R6: the gun's own (shotgun: its pellet falloff), the class default when the class changed (shotgun: the class warhead), parts on top.
  std::optional<hazeShotgun::FalloffSpec> ownFalloff;
  if(sg)ownFalloff=sg->falloff;else if(const auto it=ballistics::distanceFalloffs.find(weapon);it!=ballistics::distanceFalloffs.end())ownFalloff=*it->second;
  const auto baseFalloff=!classChanged||sg?ownFalloff:effClass==hazeShotgun::shotgunClass?std::optional{hazeShotgun::classWarhead.falloff}:hazeInstance::classFalloff(effClass);
  const auto nowFalloff=hazeInstance::withParts(baseFalloff,parts.percent[static_cast<std::size_t>(hazeMods::Field::falloffStart)],
   parts.percent[static_cast<std::size_t>(hazeMods::Field::falloffEnd)],parts.falloffMinAdd);
  auto falloffText=[](const std::optional<hazeShotgun::FalloffSpec>& x)->std::string{
   if(!x)return HZT("해당 없음");
   return number(x->start.value/hazeShotgun::WorldUnitsPerFoot,0)+" ~ "+number(x->end.value/hazeShotgun::WorldUnitsPerFoot,0)+" ft · "+HZT("최소")+" "+number(x->minimum.value);};
  add(HZT("거리 감쇠"),falloffText(nowFalloff),was(falloffText(nowFalloff),falloffText(ownFalloff)));
 }
 if(sg){
  add(HZT("펠릿 수"),std::to_string(now.pellets)+HZT("개"),delta(now.pellets,base.pellets,0));
  add(HZT("펠릿 퍼짐 · 좌우 / 상하"),"±"+number(now.pelletH)+"° / ±"+number(now.pelletV)+"°",pairDelta(now.pelletH,base.pelletH,now.pelletV,base.pelletV));
  add(HZT("장전 방식"),sg->reload==hazeShotgun::ReloadType::ShellByShell?HZT("쉘 삽입형"):HZT("탄창 교체형"));
 }
 json+="],\"effects\":[";
 bool firstGroup=true;
 if(!preview)for(const auto& g:effects(weapon,ammo,*row,v,sg,perk,loadout)){
  json+=std::string(firstGroup?"":",")+"{\"source\":\""+escape(g.source)+"\",\"items\":[";firstGroup=false;
  for(std::size_t i=0;i<g.items.size();++i)json+=std::string(i?",":"")+"{\"label\":\""+escape(g.items[i].first)+"\",\"value\":\""+escape(g.items[i].second)+"\"}";
  json+="]}";
 }
 json+="]";
 // the hovered option's changes against the current instance - "<item> +|-" / "변경", the look first (view)
 if(preview){
  std::string list;auto put=[&](std::string_view label,std::string_view mark){list+=std::string(list.empty()?"":",")+"{\"label\":\""+escape(label)+"\",\"mark\":\""+escape(mark)+"\"}";};
  auto num=[&](std::string_view label,double a,double b,int places=2){if(differs(a,b,places))put(label,a>b?"+":"-");};
  if(now.damage&&base.damage)num(HZT("피해"),*now.damage,*base.damage);
  if(now.rpm&&base.rpm)num("RPM",*now.rpm,*base.rpm,1);
  num(HZT("장탄수"),now.capacity,base.capacity,0);
  if(now.tuned&&base.tuned){
   num(HZT("세로반동"),now.recoil,base.recoil);num(HZT("가로반동"),now.recoilH,base.recoilH);
   if(now.hip&&base.hip){num(HZT("일반 퍼짐 기본"),now.hip->base,base.hip->base);num(HZT("일반 퍼짐 최대"),now.hip->maximum,base.hip->maximum);}
   if(now.ads&&base.ads){num(HZT("정조준 퍼짐 기본"),now.ads->base,base.ads->base);num(HZT("정조준 퍼짐 최대"),now.ads->maximum,base.ads->maximum);}
   if(now.hip&&base.hip){num(HZT("발당 누적 퍼짐"),now.hip->bloom,base.hip->bloom);num(HZT("퍼짐 회복"),now.hip->recovery,base.hip->recovery);}
  }
  num(HZT("정조준 확대"),now.zoom,base.zoom);
  num(HZT("이동 속도"),now.speed.normal,base.speed.normal);num(HZT("정조준 이동 속도"),now.speed.aimed,base.speed.aimed);
  if(sg){num(HZT("펠릿 수"),now.pellets,base.pellets,0);num(HZT("펠릿 퍼짐 좌우"),now.pelletH,base.pelletH);num(HZT("펠릿 퍼짐 상하"),now.pelletV,base.pelletV);}
  const auto &A=preview->after,&B=preview->current;using hazeMods::Field;
  for(auto f:{Field::projectileSpeed,Field::muzzleFlash,Field::adsStamina,Field::criticalBase,Field::falloffStart,Field::falloffEnd})num(fieldLabel(f),A.multiplier(f),B.multiplier(f),3);
  num(fieldLabel(Field::falloffMin),A.falloffMinAdd,B.falloffMinAdd,3);
  if(A.silent!=B.silent)put(HZT("소음 사격"),A.silent?"+":"-");
  if(A.speedLoader!=B.speedLoader)put(HZT("스피드 로더"),A.speedLoader?"+":"-");
  if(A.sniperScope!=B.sniperScope)put(HZT("스코프 화면"),A.sniperScope?"+":"-");
  if(A.action!=B.action||A.rate!=B.rate||A.semiInterval!=B.semiInterval)put(fieldLabel(Field::action),HZT("변경"));
  if(A.cls!=B.cls)put(fieldLabel(Field::cls),HZT("변경"));
  if(A.selector!=B.selector)put(fieldLabel(Field::selector),HZT("변경"));
  if(A.spinup!=B.spinup)put(fieldLabel(Field::spinup),HZT("변경"));
  if(A.pose!=B.pose)put(fieldLabel(Field::pose),HZT("변경"));
  if(A.ammo!=B.ammo)put(fieldLabel(Field::ammo),HZT("변경"));
  json+=",\"changes\":["+list+"],\"look\":"+(preview->look?"true":"false");
 }
 json+=",\"note\":\"";
 std::string note=HZT("서서 정지한 상태 · 상시 효과만 반영. 괄호 안은 개조 부품·강화·상시 퍽이 없는 기본값 대비 변화량입니다. 피해는 무기+선택 탄약 기준이며 대상 방어·종족·부위·거리·발동 효과는 적용 전입니다. 외부 효과와 엔진의 별도 피해 보정은 포함하지 않습니다.");
 if(sg)note+=HZT(" 피해는 펠릿 1개 기준입니다.");
 note+=HZT(" 거리 감쇠는 피해가 줄기 시작하는 거리 ~ 최대로 준 거리와 그때의 최소 배율입니다.");
 if(classChanged)note+=HZT(" 총기군이 바뀐 총은 그 총기군의 탄을 씁니다. 바꿀 때 장전돼 있던 탄은 인벤토리에 그대로 남습니다.");   // R5
 if(!ammo)note+=HZT(" 선택 탄약을 확인하지 못해 피해를 표시하지 않았습니다.");
 if(preview)note=std::string(HZT("미리보기: "))+preview->label+HZT(" 장착 시 수치입니다. 괄호 안은 지금 장착 상태 대비 변화량입니다. 아직 장착되지 않았습니다.");
 json+=escape(note)+"\""+(preview?",\"preview\":\""+escape(preview->label)+"\"":std::string{})+"}";return json;
}
}
