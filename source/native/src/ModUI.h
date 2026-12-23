#pragma once
#include "IniCache.h"
#include "DiagLog.h"
#include "../../shared/HazeText.h"
#include "ModRuntime.h"
#include "ModKeyPolicy.h"
#include "HazeMagelight.h"   // Magelight UI host (PrismaUI V1 interface)
#include <atomic>
#include <fstream>
#include <limits>
#include <string>

// weapon modification window (PrismaUI view HazeModWorkbench), user mockup
// parts owned on the left, the held gun in the middle with five slot boxes,
// drag a part onto its slot to install, double-click a slot to remove, click the gun
// name to pick another Haze gun from the inventory (it is equipped, then modified).
// Opened with the MCM key [Keys] iModMenu (unassigned by default). The game pauses
// while the window has focus. Every PrismaUI callback is moved to the main thread and
// carries the session it was queued in; a load / new game drops older work.
// nothing but the key file is touched during DataLoaded; the view and the
// event sinks are created at the first session start (the C09 build stalled DataLoaded).
namespace hazeModUI {
using namespace hazeMods;
inline PRISMA_UI_API::IVPrismaUI1* api=nullptr;
inline PrismaView view=0;
inline std::atomic_bool domReady=false;
// Equip notifications may be delivered by a VM thread. Only this visibility
// gate is read there; the UI work itself is still dispatched through task().
inline std::atomic_bool shown=false;
inline std::atomic<std::uint32_t> key=0;
inline std::atomic<std::uint64_t> session=1;              // bumped at PreLoadGame / session start
inline bool initialized=false;
inline void flushLog(){if(auto l=spdlog::default_logger())l->flush();}
struct AmmoInfo{int loaded=0,capacity=0,stock=0;const char* ammo="";};
inline AmmoInfo(*ammoInfo)()=nullptr;                     // set by Plugin.cpp (its magazine)
// Main-thread, read-only statistics. JSON object, inserted under gun.stats.
inline std::string(*statsInfo)(RE::TESObjectWEAP*)=nullptr;
// Follow-up 3: the stats of the held gun with one option applied (hazeModRuntime::preview request); "" = none.
inline std::string(*previewInfo)(RE::TESObjectWEAP*,const std::string&)=nullptr;
inline void(*afterChange)()=nullptr;   // P8: FavoriteLooks::preloadHeld (set at data loaded)
// (Y wheel). Set by Plugin.cpp, main thread: the held gun's wheel fields ("" = no Haze / pack gun held:
// Y opens the mod window directly, A12) and the cell actions (laser / flash / selector).
inline std::string(*wheelState)()=nullptr;
inline void(*wheelOpening)()=nullptr;   // the wheel opens - the plugin ends ADS / shoulder aim first
inline void(*wheelAct)(std::string_view)=nullptr;
inline PrismaView wheelView=0;
inline std::chrono::steady_clock::time_point padBAt{};   // review L4: the gamepad B that closed them (TweenMenu)
inline std::chrono::steady_clock::time_point escAt{};   // the Esc that closed the wheel / mod window
inline std::atomic_bool wheelDom=false,wheelShown=false;
inline bool dotShown=false;

inline void notify(const char* text){using F=void(*)(const char*,const char*,bool);static REL::Relocation<F> f{REL::ID(hazeRuntime::notificationID)};f(text,nullptr,false);}   // H6: was the AE ID on every runtime
inline std::string esc(std::string_view s){
 std::string o;o.reserve(s.size()+8);
 for(unsigned char c:s){
  if(c=='"'||c=='\\'){o+='\\';o+=static_cast<char>(c);}
  else if(c<0x20){char b[8];std::snprintf(b,sizeof b,"\\u%04x",c);o+=b;}
  else o+=static_cast<char>(c);
 }
 return o;
}
constexpr const char* slotName(Slot s){
 switch(s){case Slot::magazine:return "magazine";case Slot::muzzle:return "muzzle";case Slot::barrel:return "barrel";case Slot::stock:return "stock";case Slot::mount:return "mount";default:return "";}
}
constexpr const char* why(Refusal r){
 switch(r){
  case Refusal::none:return "";case Refusal::unknownPart:return HZT("알 수 없는 부품입니다");case Refusal::unusable:return HZT("현재 사용할 수 없는 부품입니다");
  case Refusal::notAllowed:return HZT("이 총기에는 장착할 수 없습니다");case Refusal::wrongSlot:return HZT("다른 위치의 부품입니다");
  case Refusal::slotTaken:return HZT("이미 개조된 위치입니다. 먼저 해제하세요");case Refusal::emptySlot:return HZT("비어 있는 위치입니다");
  case Refusal::mixedOperators:return HZT("함께 장착할 수 없는 부품 조합입니다");case Refusal::samePart:return HZT("이미 장착된 부품입니다");
 }
 return "";
}

// ---- MCM key ----------------------------------------------------------------------
inline void readKey(){
 std::uint32_t k=0;
 for(auto path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
  auto in=hazeIni::open(path);std::string line;bool keys=false;
  while(std::getline(in,line))readModMenuKeyLine(line,keys,k);
 }
 if(key.exchange(k)!=k)SKSE::log::info("Weapon mod window key={}",k);
}

// ---- state -------------------------------------------------------------------------
inline std::string state(std::string_view message={}){
 std::scoped_lock guard(hazeModRuntime::lock);
 auto p=RE::PlayerCharacter::GetSingleton();
 auto weapon=hazeModRuntime::rightHandHaze();
 const auto row=weapon?hazeModRuntime::rowOf(weapon):std::nullopt;
 const auto loadout=hazeModRuntime::loadoutOfEquipped();
 std::string j="{";
 if(weapon&&row){
  auto x=hazeModRuntime::wornList(weapon);
  auto t=x?x->GetByType<RE::ExtraTextDisplayData>():nullptr;
  const auto info=ammoInfo?ammoInfo():AmmoInfo{};
  j+="\"gun\":{\"name\":\""+esc(t&&t->displayName.c_str()?t->displayName.c_str():weapon->GetName())+"\",\"cls\":"+std::to_string(variants[*row].cal)+
     ",\"mods\":"+std::to_string(loadout.count())+",\"loaded\":"+std::to_string(info.loaded)+",\"capacity\":"+std::to_string(info.capacity)+
     ",\"stock\":"+std::to_string(info.stock)+",\"ammo\":\""+esc(info.ammo?info.ammo:"")+"\",\"stats\":"+
     (statsInfo?statsInfo(weapon):HZT("{\"rows\":[],\"note\":\"스펙 정보를 확인할 수 없습니다\"}"))+"},";
  // Tier upgrade (one step, one matching kit, no gold, parts kept). Changes are the change of the
  // gun's own value at the next tier, from the user's targets.
  const auto& c=hazeModRuntime::catalog;
  const auto tv=hazeModRuntime::tiersOf(weapon,*row);   // pack TIER
  const auto cur=currentTier(tv,loadout);const auto can=hazeModRuntime::tierUpgradable(weapon,*row)?canUpgrade(tv,loadout):Upgrade::noTarget;   // P5a-2: pack tier = base tier only
  const auto ki=hazeUpgradeKits::forCurrentTier(cur);
  const auto kit=ki?hazeModRuntime::upgradeKits[*ki]:nullptr;
  const int owned=hazeModRuntime::count(kit);
  char kitId[9]{};if(ki)std::snprintf(kitId,sizeof kitId,"%X",hazeUpgradeKits::catalog[*ki].local);
  j+="\"tier\":{\"current\":"+std::to_string(cur)+",\"next\":"+std::to_string(can==Upgrade::ok?cur+1:0)+",\"cost\":0,\"kit\":";
  j+=ki?"{\"id\":\""+std::string(kitId)+"\",\"name\":\""+esc(HZT(hazeUpgradeKits::catalog[*ki].name))+"\",\"count\":"+std::to_string(owned)+",\"required\":1}":"null";
  j+=",\"can\":"+std::string(can==Upgrade::ok&&kit&&owned>=1?"true":"false")+",\"why\":\""+
     (can==Upgrade::maxTier?HZT("최고 티어입니다"):can!=Upgrade::ok?HZT("강화 목표가 아직 없습니다"):!kit?HZT("강화 키트 아이템을 찾을 수 없습니다(ESP 확인)"):owned<1?HZT("해당 티어의 총기 개량 키트 1개가 필요합니다"):"")+"\",\"changes\":[";
  if(can==Upgrade::ok){
   constexpr std::array<std::pair<Field,const char*>,10> labels{{{Field::damage,HZK("피해")},{Field::rpm,HZK("연사력")},{Field::recoil,HZK("반동")},{Field::spread,HZK("기본 탄퍼짐")},
    {Field::bloom,HZK("연사 퍼짐")},{Field::maxSpread,HZK("최대 탄퍼짐")},{Field::recovery,HZK("퍼짐 회복")},{Field::pelletH,HZK("펠릿 좌우")},{Field::pelletV,HZK("펠릿 상하")},{Field::criticalBase,HZK("치명타 기본 피해")}}};
   const auto& step=(*tv.steps)[cur+1];bool firstChange=true;
   // B1: a gun with MODTIERVALUE looks - the whole value (factor x (1 + pct)) at this and the next tier
   std::optional<Modifiers> wholeNow,wholeNext;
   if(const auto* e=hazeModRuntime::extOf(weapon);e&&hazePack::tierValues(*e)){
    const auto* eq=hazeModRuntime::find(hazeModRuntime::equippedId);
    hazeModRuntime::Instance probe{};if(eq&&eq->weapon==weapon->GetFormID())probe=*eq;else probe.weapon=weapon->GetFormID();
    wholeNow=hazeModRuntime::modifiersOf(probe,false);probe.loadout.tier=static_cast<std::uint8_t>(cur+1);wholeNext=hazeModRuntime::modifiersOf(probe,false);}
   auto whole=[](const Modifiers& m,std::size_t i){return m.tier[i]*(1.f+m.percent[i]/100.f);};
   for(const auto& [f,rawLabel]:labels){const char* label=HZT(rawLabel);   // H4: translated at output
    const auto& previous=(*tv.steps)[cur];
    const auto i=static_cast<std::size_t>(f);
    const bool wholeChanged=wholeNow&&wholeNext&&std::fabs(whole(*wholeNow,i)-whole(*wholeNext,i))>1e-6f;
    if(!step.has[i]&&!(cur>tv.base&&previous.has[i])&&!wholeChanged)continue;
    const float before=wholeNow&&wholeNext?whole(*wholeNow,i):cur>tv.base&&previous.has[i]?previous.factor[i]:1.f;
    const float after=wholeNow&&wholeNext?whole(*wholeNext,i):step.has[i]?step.factor[i]:1.f;
    // A T2->T3 preview compares with T2, not with the original T1 value.
    // A zero starting value has no finite percentage: do not invent one.
    const double pct=before>0?(static_cast<double>(after)/before-1.0)*100.0:after==0?0.0:std::numeric_limits<double>::quiet_NaN();
    const std::string delta=std::isfinite(pct)&&std::fabs(pct)<=1000000000.0?std::to_string(std::llround(pct)):"null";
    j+=std::string(firstChange?"":",")+"{\"label\":\""+label+"\",\"pct\":"+delta+HZT(",\"text\":\"변경\"}");firstChange=false;
   }
  }
  j+="]},";
  j+=std::string("\"reset\":{\"can\":")+(hazeModRuntime::atDefault(weapon)?"false":"true")+"},";   // 개조 초기화
 }else j+="\"gun\":null,\"tier\":null,\"reset\":null,";
 // P5a-2: an FO4-style pack gun: positions, its looks and kits; the Haze slots / parts stay empty.
 const auto* ext=weapon?hazeModRuntime::extOf(weapon):nullptr;
 if(ext){
  const auto in=hazeModRuntime::find(hazeModRuntime::equippedId);
  j+="\"ext\":{\"positions\":[";
  for(std::size_t p=0;p<ext->positions.size();++p){
   const auto& pos=ext->positions[p];auto kit=hazeModRuntime::extKit(pos);
   const auto cur=in&&p<in->looks.size()?in->looks[p]:none;
   j+=std::string(p?",":"")+"{\"index\":"+std::to_string(p)+",\"id\":\""+esc(pos.id)+"\",\"name\":\""+esc(pos.name)+"\",\"kit\":\""+esc(kit&&kit->GetName()?kit->GetName():"")+
      "\",\"kitCount\":"+std::to_string(hazeModRuntime::count(kit))+",\"free\":"+(pos.free?"true":"false")+
      [&]{const int b=in?hazePack::blockerOf(*ext,in->looks,p):-1;if(b<0)return std::string();
          std::string at;for(const auto& q:ext->positions)if(q.list==ext->looks[static_cast<std::size_t>(b)].list){at=q.name;break;}   // the blocker's position
          return ",\"blockedBy\":\""+esc(ext->looks[static_cast<std::size_t>(b)].name)+"\",\"blockedAt\":\""+esc(at)+"\"";}()+   // MODBLOCK
      ",\"default\":"+(pos.hasDefault?"{\"index\":"+std::to_string(pos.defaultLook)+",\"name\":\""+esc(pos.defaultName)+"\"}":std::string("null"))+",\"look\":";
   if(cur>=0&&static_cast<std::size_t>(cur)<ext->looks.size()){const auto& l=ext->looks[static_cast<std::size_t>(cur)];
    j+="{\"index\":"+std::to_string(cur)+",\"id\":\""+esc(l.id)+"\",\"name\":\""+esc(l.name)+"\",\"kind\":\""+esc(l.kind)+"\",\"desc\":\""+esc(l.description)+"\",\"free\":"+(l.free?"true":"false")+"}";}
   else j+="null";
   j+=",\"options\":[";bool firstOption=true;
   for(std::size_t l=0;l<ext->looks.size();++l){const auto& lk=ext->looks[l];if(lk.list!=pos.list)continue;
    // a MODVARIANT display look no parent state allows is not a choice - not listed.
    if(static_cast<int>(l)!=cur&&!(pos.hasDefault&&pos.defaultLook==static_cast<int>(l))&&hazePack::displayOnly(*ext,p,static_cast<int>(l)))continue;
    // G07-RAIL-01 /: a look the parent's rule does not allow now is listed locked, with
    // what it needs ("필요: <position> — <look>[, ...] 중 하나"); the installed one and the default are never locked.
    std::string locked;
    if(static_cast<int>(l)!=cur&&!(pos.hasDefault&&pos.defaultLook==static_cast<int>(l))&&!hazePack::allowedLook(*ext,in?in->looks:hazeModRuntime::noLooks,p,static_cast<int>(l))){
     // every parent position that can allow it, " / " between positions; any one is enough
     const auto needs=hazePack::allowingAll(*ext,p,static_cast<int>(l));std::string names,parts;std::size_t total=0;
     for(const auto& n:needs){const auto& pp=ext->positions[static_cast<std::size_t>(n.position)];names+=(names.empty()?"":"·")+pp.name;
      if(n.states.empty())continue;parts+=std::string(parts.empty()?"":" / ")+pp.name+" — ";
      for(std::size_t i=0;i<n.states.size();++i){if(i)parts+=", ";parts+=n.states[i]<0?(pp.hasDefault?pp.defaultName:std::string(HZT("비어 있음"))):ext->looks[static_cast<std::size_t>(n.states[i])].name;}
      total+=n.states.size();}
     if(parts.empty())locked=std::string(HZT("어떤 "))+names+HZT(" 구성에서도 달 수 없습니다");
     else{locked=std::string(HZT("필요: "))+parts;if(total>1)locked+=HZT(" 중 하나");}
    }
    // a parent look an installed child would not fit under (installLook refuses it) - listed locked
    // with that child. A blocked position keeps its MODBLOCK text (the view adds it).
    if(locked.empty()&&in&&static_cast<int>(l)!=cur&&!(pos.hasDefault&&pos.defaultLook==static_cast<int>(l))&&hazePack::blockerOf(*ext,in->looks,p)<0)
     if(const int c=hazePack::blockingChild(*ext,in->looks,p,static_cast<int>(l));c>=0&&in->looks[static_cast<std::size_t>(c)]>=0)
      locked=std::string(HZT("함께 쓸 수 없음: "))+ext->positions[static_cast<std::size_t>(c)].name+HZT("의 ")+
             ext->looks[static_cast<std::size_t>(in->looks[static_cast<std::size_t>(c)])].name+HZT(" (먼저 해제)");
    j+=std::string(firstOption?"":",")+"{\"index\":"+std::to_string(l)+",\"id\":\""+esc(lk.id)+"\",\"name\":\""+esc(lk.name)+"\",\"kind\":\""+esc(lk.kind)+"\",\"desc\":\""+esc(lk.description)+
       "\",\"default\":"+(pos.hasDefault&&pos.defaultLook==static_cast<int>(l)?"true":"false")+",\"free\":"+(lk.free?"true":"false")+
       (locked.empty()?std::string():",\"locked\":\""+esc(locked)+"\"")+"}";firstOption=false;}
   j+="]}";
  }
  j+="]},";
 }
 j+="\"slots\":[";
 for(std::size_t s=0;s<slotCount;++s){
  bool allowed=false;
  if(row&&!ext)for(const auto& part:hazeModRuntime::catalog.parts)if(part.usable&&static_cast<std::size_t>(part.slot)==s&&part.allowed[*row]){allowed=true;break;}
  const auto index=loadout.parts[s];
  j+=std::string(s?",":"")+"{\"slot\":\""+slotName(static_cast<Slot>(s))+"\",\"allowed\":"+(allowed?"true":"false")+",\"part\":";
  if(index!=none&&static_cast<std::size_t>(index)<hazeModRuntime::catalog.parts.size()){
   const auto& part=hazeModRuntime::catalog.parts[index];
   j+="{\"id\":\""+esc(part.id)+"\",\"name\":\""+esc(hazeModRuntime::partName(static_cast<std::size_t>(index)))+"\",\"desc\":\""+esc(part.description)+"\"}";
  }else j+="null";
  j+="}";
 }
 j+="],\"parts\":[";
 bool first=true;
 for(const auto i:hazePartInventory::displayParts(hazeModRuntime::catalog,row)){
  const auto& part=hazeModRuntime::catalog.parts[i];
  const int n=hazeModRuntime::partCount(i);
  if(!part.usable||n<1||ext)continue;   // P5a-2: no Haze parts on an FO4-style gun
  const auto r=row?canInstall(hazeModRuntime::catalog,loadout,*row,part.id):Refusal::notAllowed;
  if(row&&r==Refusal::notAllowed)continue;   // P5a: only the parts this gun can take (every part of an owned kit's slot is offered)
  const auto kit=hazeModRuntime::purchaseItem(i);
  j+=std::string(first?"":",")+"{\"id\":\""+esc(part.id)+"\",\"name\":\""+esc(hazeModRuntime::partName(i))+"\",\"slot\":\""+slotName(part.slot)+"\",\"count\":"+std::to_string(n)+",\"kit\":\""+esc(kit&&kit->GetName()?kit->GetName():"")+"\""+
     ",\"desc\":\""+esc(part.description)+"\",\"fits\":"+(r==Refusal::none?"true":"false")+",\"why\":\""+(row?why(r):HZT("총기를 먼저 선택하세요"))+"\"}";
  first=false;
 }
 j+="],\"guns\":[";
 first=true;
 auto inv=p?p->GetInventoryChanges():nullptr;
 if(inv&&inv->entryList)for(auto e:*inv->entryList){
  auto w=e&&e->object?e->object->As<RE::TESObjectWEAP>():nullptr;
  if(!w||!hazeModRuntime::rowOf(w))continue;
  const int total=hazeModRuntime::count(w);int modified=0;
  if(e->extraLists)for(auto x:*e->extraLists){
   const auto id=hazeModRuntime::idOf(x);if(!id||!hazeModRuntime::find(id))continue;++modified;
   auto t=x->GetByType<RE::ExtraTextDisplayData>();
   const bool on=x->HasType(RE::ExtraDataType::kWorn);
   j+=std::string(first?"":",")+"{\"token\":\"i:"+std::to_string(id)+"\",\"name\":\""+esc(t&&t->displayName.c_str()?t->displayName.c_str():w->GetName())+"\",\"equipped\":"+(on?"true":"false")+"}";
   first=false;
  }
  if(total>modified){
   char token[16];std::snprintf(token,sizeof token,"f:%08X",w->GetFormID());
   const bool on=weapon==w&&!hazeModRuntime::equippedInstance();
   j+=std::string(first?"":",")+"{\"token\":\""+token+"\",\"name\":\""+esc(w->GetName())+(total-modified>1?" x"+std::to_string(total-modified):"")+"\",\"equipped\":"+(on?"true":"false")+"}";
   first=false;
  }
 }
 j+="],\"message\":\""+esc(message)+"\"}";
 return j;
}
inline void push(std::string_view message={}){if(api&&view&&domReady.load()&&shown){const auto s=state(message);api->InteropCall(view,"hazeModState",s.c_str());}}
// Queue main-thread work that is dropped if a load / new game happened in between.
template<class F>void task(F&& f){
 const auto token=session.load();
 SKSE::GetTaskInterface()->AddTask([token,f=std::forward<F>(f)]()mutable{if(token==session.load())f();});
}

// ---- open / close -------------------------------------------------------------------
// another window takes input: an engine menu by its flags (Modex, RaceMenu, PrismaUI focus, every vanilla
// menu), the named menus below, a text field, or an SKSE Menu Framework (ImGui) window. The key press is then ignored
// without a message: it was meant for that window.
// a text field, a named menu or an ImGui window - a real other window (not what the Y wheel leaves behind).
inline bool realWindowOpen(){
 auto ui=RE::UI::GetSingleton();
 if(!ui)return true;
 if(auto controls=RE::ControlMap::GetSingleton();controls&&controls->GetRuntimeData().textEntryCount>0)return true;
 for(auto m:{RE::DialogueMenu::MENU_NAME,RE::BarterMenu::MENU_NAME,RE::ContainerMenu::MENU_NAME,RE::InventoryMenu::MENU_NAME,RE::MagicMenu::MENU_NAME,
             RE::JournalMenu::MENU_NAME,RE::MapMenu::MENU_NAME,RE::Console::MENU_NAME,RE::LoadingMenu::MENU_NAME,RE::CraftingMenu::MENU_NAME,
             RE::LockpickingMenu::MENU_NAME,RE::SleepWaitMenu::MENU_NAME,RE::FavoritesMenu::MENU_NAME,RE::TweenMenu::MENU_NAME,
             RE::MessageBoxMenu::MENU_NAME,RE::RaceSexMenu::MENU_NAME})
  if(ui->IsMenuOpen(m))return true;   // also when a menu mod (unpaused menus) changed the flags below
 static const auto framework=[]{auto dll=GetModuleHandleW(L"SKSEMenuFramework.dll");return dll?reinterpret_cast<bool(*)()>(GetProcAddress(dll,"IsAnyBlockingWindowOpened")):nullptr;}();
 return framework&&framework();
}
inline bool otherWindowOpen(){
 auto ui=RE::UI::GetSingleton();
 if(!ui||ui->GameIsPaused())return true;
 for(const auto& menu:ui->menuStack)if(menu&&menuTakesInput(menu->menuFlags.underlying()))return true;
 return realWindowOpen();
}
// the window only works on Haze guns the player carries (the same entries as its gun list).
inline bool carriesHazeGun(){
 auto p=RE::PlayerCharacter::GetSingleton();auto inv=p?p->GetInventoryChanges():nullptr;
 if(inv&&inv->entryList)for(auto e:*inv->entryList){
  auto w=e&&e->object?e->object->As<RE::TESObjectWEAP>():nullptr;
  if(w&&hazeModRuntime::rowOf(w)&&hazeModRuntime::count(w)>0)return true;
 }
 return false;
}
inline const char* blocked(){
 auto p=RE::PlayerCharacter::GetSingleton();
 if(!p)return HZT("지금은 개조할 수 없습니다");
 if(p->IsDead())return HZT("지금은 개조할 수 없습니다");
 if(p->IsInCombat())return HZT("전투 중에는 개조할 수 없습니다");
 if(p->IsOnMount())return HZT("탑승 중에는 개조할 수 없습니다");
 if(!carriesHazeGun())return HZT("인벤토리에 Haze 총기가 없습니다");
 return nullptr;
}
// fromWheel (fix): opened by the Y wheel's mod cell - the wheel's own PrismaUI focus is not another window.
inline void open(bool fromWheel=false){
 if(shown)return;
 if(!fromWheel&&otherWindowOpen()){static unsigned busy=0;if(busy++<8)HAZE_DIAG_INFO("Weapon mod window: another window takes input - key ignored");return;}
 if(!api||!view||!domReady.load()){notify(HZT("Haze: 개조 창을 열 수 없습니다 (Magelight UI 없음)"));return;}
 if(!hazeModRuntime::catalog.versionOk){notify(HZT("Haze: 개조 부품 설정 파일이 없습니다"));return;}
 using clock=std::chrono::steady_clock;const auto t0=clock::now();   // P7 (test builds): which step of the opening frame costs
 const auto ms=[](clock::time_point a,clock::time_point b){return std::chrono::duration<double,std::milli>(b-a).count();};
 hazeModRuntime::convertLegacyParts("mod window");   // P5a
 if(auto reason=blocked()){notify((std::string("Haze: ")+reason).c_str());return;}
 const auto t1=clock::now();
 hazeModRuntime::refresh();
 const auto t2=clock::now();
 shown=true;
 push();
 const auto t3=clock::now();
 api->Show(view);
 if(!api->Focus(view,true)){shown=false;api->Hide(view);notify(HZT("Haze: 개조 창을 열 수 없습니다"));SKSE::log::warn("Weapon mod window: Focus failed");return;}
 HAZE_DIAG_INFO("Weapon mod window opened");
 if(hazeDiagOn()){static unsigned logs=0;if(logs++<16)SKSE::log::info("Weapon mod window open (test): convert+check={:.2f} ms refresh={:.2f} ms list={:.2f} ms show+focus={:.2f} ms",ms(t0,t1),ms(t1,t2),ms(t2,t3),ms(t3,clock::now()));}
 if(afterChange)afterChange();   // P8: preload the shown looks while the game is paused
}
inline void close(){
 if(!shown)return;
 shown=false;
 // 1.0 final review: Esc / B close the window natively, so the page is told - a pending reset
 // confirmation, the gun list or a part being dragged would otherwise still be there when the window opens again.
 if(api&&view){if(domReady.load())api->InteropCall(view,"hazeModClosed","");api->Unfocus(view);api->Hide(view);}
 HAZE_DIAG_INFO("Weapon mod window closed");
}

// ----: the Y wheel -------------------------------------------------------
// Opens on Y while a Haze / pack gun is held, also in combat; pauses the game while open. The mod cell follows the
// window's own conditions (blocked() - e.g. combat) and shows the reason; the other cells act at once and stay open.
inline unsigned closeKeyVK(){const auto k=key.load();return k&&k<256?MapVirtualKeyW(k,MAPVK_VSC_TO_VK):0u;}
inline std::string wheelJson(std::string_view message={}){
 const char* reason=!hazeModRuntime::catalog.versionOk?HZT("개조 부품 설정 파일이 없습니다"):blocked();
 const std::string fields=wheelState?wheelState():std::string{};
 std::string s="{\"mod\":{\"ok\":";s+=reason?"false":"true";s+=",\"reason\":\""+esc(reason?reason:"")+"\"},";
 if(!fields.empty())s+=fields+",";   // (1): no double comma when the held gun gives no fields
 s+="\"message\":\""+esc(message)+"\",\"closeKey\":"+std::to_string(closeKeyVK());
 s+=",\"labels\":{\"mod\":\""+esc(HZT("개조창"))+"\",\"laser\":\""+esc(HZT("레이저"))+"\",\"flash\":\""+esc(HZT("후레쉬"))+"\",\"selector\":\""+esc(HZT("조정간"))+
      "\",\"on\":\""+esc(HZT("켜짐"))+"\",\"off\":\""+esc(HZT("꺼짐"))+"\",\"open\":\""+esc(HZT("열기"))+"\",\"unusable\":\""+esc(HZT("사용 불가"))+
      "\",\"safe\":\""+esc(HZT("안전"))+"\",\"paused\":\""+esc(HZT("게임 일시정지"))+
      "\",\"bipod\":\""+esc(HZT("양각대"))+"\",\"stock\":\""+esc(HZT("개머리판"))+"\",\"sight\":\""+esc(HZT("가늠자"))+"\",\"unfold\":\""+esc(HZT("펴짐"))+"\",\"fold\":\""+esc(HZT("접힘"))+
      "\",\"reticle\":\""+esc(HZT("스코프 조준선"))+"\",\"dflt\":\""+esc(HZT("기본"))+"\",\"r0\":\""+esc(HZT("01 십자선"))+
      "\",\"r1\":\""+esc(HZT("02 밀도트"))+"\",\"r2\":\""+esc(HZT("03 레드 서클"))+"\",\"r3\":\""+esc(HZT("04 정밀 거리"))+
      "\",\"r4\":\""+esc(HZT("05 굵은 기둥"))+"\",\"r5\":\""+esc(HZT("06 PSO"))+
      "\",\"aim\":\""+esc(HZT("조준 전환"))+"\",\"aimMain\":\""+esc(HZT("조준경"))+"\",\"aimAlt\":\""+esc(HZT("위 도트"))+
      "\",\"zoomUnit\":\""+esc(HZT("배"))+"\",\"nextAds\":\""+esc(HZT("다음 정조준부터"))+"\"}}";   // no control hint bar
 return s;
}
inline void pushWheel(std::string_view message={}){if(api&&wheelView&&wheelDom.load()&&wheelShown){const auto s=wheelJson(message);api->InteropCall(wheelView,"hazeWheelState",s.c_str());}}
inline void closeWheel(){
 if(!wheelShown)return;
 wheelShown=false;
 if(api&&wheelView){api->Unfocus(wheelView);api->InteropCall(wheelView,"hazeWheelClosed","");if(!dotShown)api->Hide(wheelView);}
 HAZE_DIAG_INFO("Weapon wheel closed");
}
inline void openWheel(){
 if(wheelShown||shown||otherWindowOpen())return;
 auto p=RE::PlayerCharacter::GetSingleton();if(!p||p->IsDead())return;
 if(!api||!wheelView||!wheelDom.load()||!wheelState||wheelState().empty()){open();return;}   // A12: no gun held -> the mod window
 if(wheelOpening)wheelOpening();
 wheelShown=true;
 api->Show(wheelView);pushWheel();
 if(!api->Focus(wheelView,true)){wheelShown=false;api->InteropCall(wheelView,"hazeWheelClosed","");if(!dotShown)api->Hide(wheelView);   // DOM + dot back
  SKSE::log::warn("Weapon wheel: Focus failed");return;}
 HAZE_DIAG_INFO("Weapon wheel opened");
}
// The mod window after the wheel let the game run again (a menu may need a frame or two to leave the stack).
// the wheel's pause / PrismaUI focus menu can outlive Unfocus past the next SKSE task
// (the task queue runs before the UI frame), so one look there saw the wheel itself as "another window". Now checked on every
// player update (none while paused): a real other window ends it at once, only the wheel's leftovers wait up to
// 0.3 s, then the window opens; a request older than 1.5 s (the game stayed paused) is dropped.
inline bool windowPending=false;inline std::chrono::steady_clock::time_point windowPendingSince{};inline unsigned windowPendingFrames=0;
inline std::uint64_t windowPendingSession=0;
inline void openWindowSoon(){windowPending=true;windowPendingSince=std::chrono::steady_clock::now();windowPendingFrames=0;windowPendingSession=session.load();}
inline void tickPendingWindow(){   // main thread, the player update
 if(!windowPending)return;
 if(windowPendingSession!=session.load()||wheelShown||shown){windowPending=false;return;}
 ++windowPendingFrames;
 const auto age=std::chrono::steady_clock::now()-windowPendingSince;
 if(realWindowOpen()){windowPending=false;HAZE_DIAG_INFO("Weapon wheel: mod cell -> another window took input first, mod window not opened");return;}
 if(age>std::chrono::milliseconds(1500)){windowPending=false;HAZE_DIAG_INFO("Weapon wheel: mod cell -> too late (game paused), mod window not opened");return;}
 const bool leftover=otherWindowOpen();
 if(leftover&&age<std::chrono::milliseconds(300))return;
 windowPending=false;
 HAZE_DIAG_INFO("Weapon wheel: mod cell -> mod window (update {}{})",windowPendingFrames,leftover?", wheel focus still set after 0.3 s":"");
 open(true);
}
inline void keyPressed(){
 if(wheelShown){closeWheel();return;}
 if(wheelState&&!wheelState().empty())openWheel();else open();
}
// Main thread, every frame: the laser's red centre dot while the wheel is closed.
inline std::uint32_t dotColour=0xFF2A2A;
inline void setDot(bool on,std::uint32_t rgb=0xFF2A2A){   // the dot in the shown laser's colour
 if(!api||!wheelView||!wheelDom.load()||(on==dotShown&&(!on||rgb==dotColour)))return;
 dotShown=on;dotColour=rgb;
 char arg[16];std::snprintf(arg,sizeof arg,"%s%06X",on?"1#":"0#",static_cast<unsigned>(rgb&0xFFFFFF));
 api->InteropCall(wheelView,"hazeLaserDot",arg);
 if(on&&!wheelShown)api->Show(wheelView);else if(!on&&!wheelShown)api->Hide(wheelView);
}
inline void onWheelPick(const char* arg);
inline void onWheelClose(const char*);

// ---- JS listeners (PrismaUI thread -> main thread) -------------------------------------
inline void onInstall(const char* arg){
 std::string id=arg?arg:"";
 task([id]{
  if(!shown)return;
  // P5a-2: "ext:<position>:<look>" installs an FO4 look
  const auto r=id.rfind("ext:",0)==0?[&]{const auto c=id.find(':',4);if(c==std::string::npos)return hazeModRuntime::Result{Refusal::unknownPart,"look"};
   try{return hazeModRuntime::installLook(std::stoul(id.substr(4,c-4)),std::stoul(id.substr(c+1)));}catch(...){return hazeModRuntime::Result{Refusal::unknownPart,"look"};}}()
   :hazeModRuntime::install(id);
  push(r.reason?(r.refusal!=Refusal::none?why(r.refusal):r.reason):"");
  if(afterChange)afterChange();   // P8
 });
}
inline void onPreview(const char* arg){   // follow-up 3: read-only stats of the option under the cursor
 std::string id=arg?arg:"";
 task([id]{
  if(!shown||!api||!view)return;
  auto weapon=hazeModRuntime::rightHandHaze();
  const std::string json=id.empty()||!weapon||!previewInfo?std::string{}:previewInfo(weapon,id);
  api->InteropCall(view,"hazeModPreviewStats",json.c_str());
 });
}
inline void onRemove(const char* arg){
 std::string s=arg?arg:"";
 task([s]{
  if(!shown)return;
  const auto slot=slotFrom(s);
  hazeModRuntime::Result r;
  if(s.rfind("ext:",0)==0){try{r=hazeModRuntime::removeLook(std::stoul(s.substr(4)));}catch(...){r={Refusal::emptySlot,"slot"};}}   // P5a-2
  else r=slot?hazeModRuntime::remove(*slot):hazeModRuntime::Result{Refusal::emptySlot,"slot"};
  push(r.reason?(r.refusal!=Refusal::none?why(r.refusal):r.reason):"");
  if(afterChange)afterChange();   // P8
 });
}
inline void onSelect(const char* arg){
 std::string token=arg?arg:"";
 task([token]{
  if(!shown)return;
  auto p=RE::PlayerCharacter::GetSingleton();auto inv=p?p->GetInventoryChanges():nullptr;
  if(!inv||!inv->entryList||token.size()<3)return;
  const bool instance=token.rfind("i:",0)==0;
  std::uint32_t value=0;try{value=static_cast<std::uint32_t>(std::stoul(token.substr(2),nullptr,instance?10:16));}catch(...){return;}
  for(auto e:*inv->entryList){
   auto w=e&&e->object?e->object->As<RE::TESObjectWEAP>():nullptr;
   if(!w||!hazeModRuntime::rowOf(w))continue;
   RE::ExtraDataList* pick=nullptr;bool match=false;
   if(instance){if(e->extraLists)for(auto x:*e->extraLists)if(hazeModRuntime::idOf(x)==value){pick=x;match=true;break;}}
   else if(w->GetFormID()==value){match=true;if(e->extraLists)for(auto x:*e->extraLists)if(x&&!hazeModRuntime::idOf(x)){pick=x;break;}}
   if(!match)continue;
   RE::ActorEquipManager::GetSingleton()->EquipObject(p,w,pick,1,nullptr,false,false,true,true);
   hazeModRuntime::refresh();push();
   if(afterChange)afterChange();   // P8 (the new gun's looks; its equip finishes after the window)
   return;
  }
 });
}
inline void onClose(const char*){task([]{close();});}
inline void onWheelPick(const char* arg){
 std::string id=arg?arg:"";
 task([id]{
  if(!wheelShown)return;
  if(id=="mod"){
   const char* reason=!hazeModRuntime::catalog.versionOk?HZT("개조 부품 설정 파일이 없습니다"):blocked();
   if(reason){pushWheel(reason);return;}
   closeWheel();openWindowSoon();return;
  }
  if(wheelAct)wheelAct(id);
  pushWheel();
 });
}
inline void onWheelClose(const char*){task([]{closeWheel();});}
inline void onReset(const char*){   // 개조 초기화 (the window asked for confirmation first)
 task([]{
  if(!shown)return;
  const auto r=hazeModRuntime::resetAll();
  push(r.reason?r.reason:HZT("개조를 초기화했습니다"));
  if(afterChange)afterChange();
 });
}
inline void onUpgrade(const char*){
 task([]{
  if(!shown)return;
  const auto r=hazeModRuntime::upgrade();
  push(r.reason?r.reason:"");
 });
}

// ---- game events ----------------------------------------------------------------------
struct Events:RE::BSTEventSink<RE::InputEvent*>,RE::BSTEventSink<RE::MenuOpenCloseEvent>,RE::BSTEventSink<RE::TESEquipEvent>{
 RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* events,RE::BSTEventSource<RE::InputEvent*>*)override{
  if(shown){   // Esc / gamepad B close the window, as other menus
   for(auto e=events?*events:nullptr;e;e=e->next)if(auto b=e->AsButtonEvent();b&&b->IsDown()&&
      ((b->GetDevice()==RE::INPUT_DEVICE::kKeyboard&&b->GetIDCode()==0x01)||(b->GetDevice()==RE::INPUT_DEVICE::kGamepad&&b->GetIDCode()==0x2000))){
    (b->GetDevice()==RE::INPUT_DEVICE::kGamepad?padBAt:escAt)=std::chrono::steady_clock::now();   // no Journal / TweenMenu
    task([]{if(shown){HAZE_DIAG_INFO("Weapon mod window: Esc / B");close();}});break;}
   return RE::BSEventNotifyControl::kContinue;
  }
  if(wheelShown){   // Esc closes the Y wheel natively (the page's keydown does not arrive)
   for(auto e=events?*events:nullptr;e;e=e->next)if(auto b=e->AsButtonEvent();b&&b->IsDown()&&b->GetDevice()==RE::INPUT_DEVICE::kKeyboard&&b->GetIDCode()==0x01){
    escAt=std::chrono::steady_clock::now();
    task([]{if(wheelShown){HAZE_DIAG_INFO("Weapon wheel: Esc");closeWheel();}});return RE::BSEventNotifyControl::kContinue;}
  }
  const auto k=key.load();if(!k)return RE::BSEventNotifyControl::kContinue;
  for(auto e=events?*events:nullptr;e;e=e->next){
   if(wheelShown&&e->GetEventType()==RE::INPUT_EVENT_TYPE::kThumbstick){   // a gamepad stick aims the wheel
    // (Y quick bar): every value, the release too - the view applies press 0.5 / release 0.25 and the hold repeat
    auto t=static_cast<RE::ThumbstickEvent*>(e);
    if(!t->IsLeft())continue;   // (3): the left stick only (a drifting right stick ran the selection)
    {const std::string v=std::to_string(t->xValue)+","+std::to_string(t->yValue);
     task([v]{if(wheelShown&&api&&wheelView)api->InteropCall(wheelView,"hazeWheelStick",v.c_str());});}
    continue;
   }
   auto b=e->AsButtonEvent();
   if(wheelShown&&b&&b->IsDown()&&b->GetDevice()==RE::INPUT_DEVICE::kGamepad){   // A confirms, B closes
    if(b->GetIDCode()==0x1000)task([]{if(wheelShown&&api&&wheelView)api->InteropCall(wheelView,"hazeWheelConfirm","");});
    else if(b->GetIDCode()==0x2000){padBAt=std::chrono::steady_clock::now();task([]{closeWheel();});}
   }
   if(b&&b->IsDown()&&hazeHardware::macro(b)==k){task([]{keyPressed();});break;}   // (was open())
  }
  return RE::BSEventNotifyControl::kContinue;
 }
 RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* e,RE::BSTEventSource<RE::MenuOpenCloseEvent>*)override{
  // the Esc that closed the wheel / mod window also reaches the game's menu controls - hide that Journal again.
  if(e&&e->opening&&e->menuName==RE::JournalMenu::MENU_NAME&&std::chrono::steady_clock::now()-escAt<std::chrono::milliseconds(500)){
   escAt={};if(auto q=RE::UIMessageQueue::GetSingleton())q->AddMessage(RE::JournalMenu::MENU_NAME,RE::UI_MESSAGE_TYPE::kHide,nullptr);
   HAZE_DIAG_INFO("Weapon wheel / mod window: the Journal opened by the closing Esc was hidden");
   return RE::BSEventNotifyControl::kContinue;
  }
  // review L4: the same for the TweenMenu a closing gamepad B opens.
  if(e&&e->opening&&e->menuName==RE::TweenMenu::MENU_NAME&&std::chrono::steady_clock::now()-padBAt<std::chrono::milliseconds(500)){
   padBAt={};if(auto q=RE::UIMessageQueue::GetSingleton())q->AddMessage(RE::TweenMenu::MENU_NAME,RE::UI_MESSAGE_TYPE::kHide,nullptr);
   HAZE_DIAG_INFO("Weapon wheel / mod window: the TweenMenu opened by the closing gamepad B was hidden");
   return RE::BSEventNotifyControl::kContinue;
  }
  if(e&&!e->opening&&e->menuName==RE::JournalMenu::MENU_NAME)readKey();     // MCM lives in the journal
  return RE::BSEventNotifyControl::kContinue;
 }
 RE::BSEventNotifyControl ProcessEvent(const RE::TESEquipEvent* e,RE::BSTEventSource<RE::TESEquipEvent>*)override{
  if(shown&&e&&e->actor&&e->actor->IsPlayerRef())task([]{hazeModRuntime::refresh();push();});
  return RE::BSEventNotifyControl::kContinue;
 }
};
inline Events events;
// DataLoaded: only the key file (no engine sinks, no PrismaUI calls).
inline void init(){readKey();SKSE::log::info("Weapon mod window: key read at data load");flushLog();}
// First session start, main thread: sinks + view, each step logged and flushed.
inline void ensureStarted(){
 if(initialized)return;
 initialized=true;
 SKSE::log::info("Weapon mod window: start");flushLog();
 if(auto input=RE::BSInputDeviceManager::GetSingleton())input->AddEventSink(static_cast<RE::BSTEventSink<RE::InputEvent*>*>(&events));
 if(auto ui=RE::UI::GetSingleton())ui->AddEventSink(static_cast<RE::BSTEventSink<RE::MenuOpenCloseEvent>*>(&events));
 if(auto s=RE::ScriptEventSourceHolder::GetSingleton())s->AddEventSink(static_cast<RE::BSTEventSink<RE::TESEquipEvent>*>(&events));
 SKSE::log::info("Weapon mod window: event sinks registered");flushLog();
 api=hazeUI::acquire("HazeArsenal","Haze's Arsenal");
 if(!api){SKSE::log::warn("Weapon mod window unavailable: Magelight UI missing");flushLog();return;}
 view=api->CreateView("HazeModWorkbench/index.html",[](PrismaView){domReady=true;SKSE::log::info("Weapon mod window DOM ready");});
 if(!view){SKSE::log::error("Weapon mod window: CreateView failed");return;}
 api->Hide(view);
 hazeUI::setExitHandler(view,[]{close();});   // Magelight ended UI mode (its toggle key, a load)
 api->RegisterJSListener(view,"hazeModInstall",onInstall);
 api->RegisterJSListener(view,"hazeModRemove",onRemove);
 api->RegisterJSListener(view,"hazeModPreview",onPreview);   // follow-up 3
 api->RegisterJSListener(view,"hazeModSelect",onSelect);
 api->RegisterJSListener(view,"hazeModUpgrade",onUpgrade);
 api->RegisterJSListener(view,"hazeModReset",onReset);
 api->RegisterJSListener(view,"hazeModClose",onClose);
 SKSE::log::info("Weapon mod window: view requested");flushLog();
 // the Y wheel (and the laser dot), above the HUD views.
 wheelView=api->CreateView("HazeWeaponWheel/index.html",[](PrismaView){wheelDom=true;SKSE::log::info("Weapon wheel DOM ready");});
 if(wheelView){api->Hide(wheelView);api->SetOrder(wheelView,4);hazeUI::setExitHandler(wheelView,[]{closeWheel();});api->RegisterJSListener(wheelView,"hazeWheelPick",onWheelPick);api->RegisterJSListener(wheelView,"hazeWheelClose",onWheelClose);}
 else SKSE::log::error("Weapon wheel: CreateView failed");
}
// PreLoadGame: close now and drop every queued window task of the old session.
inline void preLoad(){++session;close();closeWheel();setDot(false);}
// Load / new game finished (main thread): start once, never leave the window open.
// r5: called from the plugin message handler while it holds the main lock. Registering event sinks there
// can deadlock with a menu/input event being dispatched to a sink that waits for that lock (load stalled after
// 'Weapon mod window: start'). Start on the next main-thread task, outside the handler.
inline void sessionStarted(){++session;close();closeWheel();setDot(false);readKey();if(auto tasks=SKSE::GetTaskInterface())tasks->AddTask([]{ensureStarted();});else ensureStarted();}
}
