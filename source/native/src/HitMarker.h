#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "IniCache.h"
#include "HitMarkerPolicy.h"
#include <chrono>
#include <fstream>
#include <mutex>
// (0.99.6): Overwatch-style hit marker / kill skull, PrismaUI view HazeHitMarker.
// The view sits above the crosshair (order 3) so it also shows over the sniper scope. Enemies only.
// The Haze hit hook runs on engine job threads: it only records (shot, target, flags) under a lock. Hostility checks,
// the kill decision and the view call happen in update() on the main thread, once per frame.
namespace hazeHitMarker {
using namespace hazeHitMarkerPolicy;
inline PRISMA_UI_API::IVPrismaUI1* api=nullptr;
inline PrismaView view=0;
inline std::atomic_bool domReady=false,active=true;
inline bool shown=false;
// Menu callbacks only publish a reload request; Settings and UI remain main-update owned.
inline std::atomic_bool settingsDirty=false;
inline void clear();
inline Settings settings;                       // main thread
inline std::mutex lock;                         // guards pending, deaths
inline Collector<> pending;
inline std::array<std::pair<std::uint32_t,double>,8> deaths{};inline std::size_t deathCount=0;
inline RecentEnemies<> recent,skulls;           // main thread
inline LastHitters<> hitters;                   // guarded by lock (hit events)
inline unsigned skippedKills=0;
// creditWait: the killing hit's own hit event may arrive just after the death event - the skull waits that long.
inline constexpr double mergeDelay=.03,killWindow=10.0,killWait=.5,creditWait=.12;
inline unsigned shownHits=0,shownKills=0;
inline double clock(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}

inline void readSettings(){
 Settings s;
 for(auto path:{"Data/MCM/Config/Haze_Arsenal/settings.ini","Data/MCM/Settings/Haze_Arsenal.ini"}){
  auto in=hazeIni::open(path);bool section=false;
  for(std::string line;std::getline(in,line);)readLine(line,section,s);
 }
 settings=s;active.store(s.enabled,std::memory_order_relaxed);
 SKSE::log::info("Hit marker settings: enabled={} kill={} headshot={} scope={} scale={:.2f} opacity={:.2f} killScale={:.2f} killOpacity={:.2f} style={}",
  s.enabled,s.kill,s.headshot,s.scope,s.scale,s.opacity,s.killScale,s.killOpacity,s.style);
}
inline std::atomic_uint missingTarget=0;
// Haze hit hook, engine job thread, player shooter with a Haze gun. reads NO engine state.
// It records only values the hook already holds: the shot key, the head/critical flags, and the target handle the engine
// filled into HitData (no handle is created). Whether the target is an enemy (hostile, not a teammate) is decided on the
// main thread in update() for every entry; the old job-thread combat-target hint (which bypassed that check) is gone.
inline void onHit(std::uint32_t targetHandle,std::uint64_t shot,bool head,bool critical){
 if(!active.load(std::memory_order_relaxed))return;
 if(!targetHandle){missingTarget.fetch_add(1,std::memory_order_relaxed);return;}
 std::scoped_lock guard(lock);
 if(!active.load(std::memory_order_relaxed))return; // recheck after a concurrent disable/clear
 pending.add(shot,targetHandle,(head?Flag::head:0u)|(critical?Flag::critical:0u),false,clock());
}
inline bool hostile(RE::Actor* actor,RE::PlayerCharacter* player){
 if(!actor||!player||actor==player||actor->IsPlayerTeammate())return false;
 return actor->IsHostileToActor(player)||actor->GetActorRuntimeData().currentCombatTarget.get().get()==player;
}
inline void update(bool scope){
 if(settingsDirty.exchange(false,std::memory_order_acq_rel)){
  const bool wasEnabled=settings.enabled;
  readSettings();
  // No marker queued under the previous settings may leak through an enable/disable transition.
  // An ordinary journal close must keep recent hits and the pending kill window.
  if(wasEnabled!=settings.enabled)clear();
 }
 if(!settings.enabled){
  if(shown&&api&&view){api->Hide(view);shown=false;}
  return; // disabled: no collector lock, handle lookup or InteropCall each frame
 }
 if(!api||!view||!domReady.load())return;
 if(!shown){api->Show(view);shown=true;}
 const double now=clock();
 std::array<Entry,64> due{};std::size_t dueCount=0;
 std::array<std::pair<std::uint32_t,double>,8> died{};std::size_t diedCount=0;
 std::array<int,8> diedLast{};
 {
  std::scoped_lock guard(lock);
  if(!pending.size()&&!deathCount)return;
  pending.flush(now,mergeDelay,[&](const Entry& e){if(dueCount<due.size())due[dueCount++]=e;});
  // A death whose pellets are still being merged waits for them (briefly); others are decided now.
  std::size_t kept=0;
  for(std::size_t i=0;i<deathCount;++i){
   if((pending.pendingFor(deaths[i].first)&&now-deaths[i].second<killWait)||now-deaths[i].second<creditWait)deaths[kept++]=deaths[i];
   else{diedLast[diedCount]=hitters.lastByPlayer(deaths[i].first);died[diedCount++]=deaths[i];}
  }
  deathCount=kept;
 }
 auto player=RE::PlayerCharacter::GetSingleton();
 unsigned flags=0;bool hit=false,kill=false;
 for(std::size_t i=0;i<dueCount;++i){
  const auto& e=due[i];auto ref=RE::TESObjectREFR::LookupByHandle(e.target);auto actor=ref?ref->As<RE::Actor>():nullptr;
  if(!hostile(actor,player))continue;   // main thread: enemy and not a teammate
  recent.mark(e.target,now);
  // A late pellet's update entry is shown only if the marker would actually change (e.g. headshot marker off).
  if(!showUpdate(e,settings))continue;   // (C08-F01): HitMarkerPolicy.h
  flags|=e.flags;hit=true;
 }
 for(std::size_t i=0;i<diedCount;++i){
  const auto id=died[i].first;
  const bool playerRecent=recent.recent(id,now,killWindow);
  if(playerRecent&&!killCredited(playerRecent,diedLast[i])){if(++skippedKills<=8)HAZE_DIAG_INFO("Hit marker kill skull skipped: another attacker hit target {:08X} last",id);continue;}
  if(playerRecent&&!skulls.recent(id,now,60)){kill=true;skulls.mark(id,now);}
 }
 if(!hit&&!kill)return;
 if(scope&&!settings.scope)return;
 const Kind k=kill&&settings.kill?Kind::kill:hit?kind(flags,settings):Kind::none;
 if(k==Kind::none)return;
 const bool skull=k==Kind::kill;   // separate size/opacity for the kill skull
 char arg[64];std::snprintf(arg,sizeof(arg),"%s|%.2f|%.2f|%u",name(k),skull?settings.killScale:settings.scale,skull?settings.killOpacity:settings.opacity,settings.style);   // N2: |style
 api->InteropCall(view,"hazeHitMarker",arg);
 if(k==Kind::kill){if(++shownKills<=8)HAZE_DIAG_INFO("Hit marker kill skull shown");}
 else if(++shownHits<=8)HAZE_DIAG_INFO("Hit marker shown kind={} scope={}",name(k),scope);
}
inline void clear(){std::scoped_lock guard(lock);pending.clear();deathCount=0;recent.clear();skulls.clear();hitters.clear();}

struct Events final:RE::BSTEventSink<RE::TESDeathEvent>,RE::BSTEventSink<RE::MenuOpenCloseEvent>,RE::BSTEventSink<RE::TESHitEvent>{
 // every hit (any attacker, any weapon or spell) in the engine's event order - see LastHitters.
 RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent* e,RE::BSTEventSource<RE::TESHitEvent>*) override {
  if(active.load(std::memory_order_relaxed)&&e&&e->target&&e->cause){
   const bool byPlayer=e->cause.get()==RE::PlayerCharacter::GetSingleton();
   std::scoped_lock guard(lock);hitters.note(e->target->GetHandle().native_handle(),byPlayer);
  }
  return RE::BSEventNotifyControl::kContinue;
 }
 RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent* e,RE::BSTEventSource<RE::TESDeathEvent>*) override {
  auto player=RE::PlayerCharacter::GetSingleton();
  // Both the dying and the completed death event may arrive; update() shows one skull per target.
  if(active.load(std::memory_order_relaxed)&&e&&player&&e->actorDying&&e->actorKiller.get()==player){
   std::scoped_lock guard(lock);
   if(active.load(std::memory_order_relaxed)&&deathCount<deaths.size())deaths[deathCount++]={e->actorDying->GetHandle().native_handle(),clock()};
  }
  return RE::BSEventNotifyControl::kContinue;
 }
 RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* e,RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override {
  if(e&&!e->opening&&e->menuName==RE::JournalMenu::MENU_NAME)settingsDirty.store(true,std::memory_order_release);   // consume on main update; no file I/O on menu callback
  return RE::BSEventNotifyControl::kContinue;
 }
};
inline Events events;
inline void init(){
 readSettings();
 api=hazeUI::acquire("HazeArsenal","Haze's Arsenal");
 if(!api){SKSE::log::warn("Hit marker unavailable: Magelight UI missing");return;}
 view=api->CreateView("HazeHitMarker/index.html",[](PrismaView){domReady=true;SKSE::log::info("Hit marker DOM ready");});
 if(view){api->Hide(view);api->SetOrder(view,3);}
 if(auto s=RE::ScriptEventSourceHolder::GetSingleton()){s->AddEventSink<RE::TESDeathEvent>(&events);s->AddEventSink<RE::TESHitEvent>(&events);}
 if(auto ui=RE::UI::GetSingleton())ui->AddEventSink<RE::MenuOpenCloseEvent>(&events);
 SKSE::log::info("Hit marker view created={}",view);
}
}
