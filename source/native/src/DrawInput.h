#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "HookGuard.h"   // S2
namespace mcm {
inline bool (*gameplayInputAllowed)()=nullptr;
inline bool (*inputOverride)(RE::ButtonEvent*)=nullptr;
inline void (*inputBegin)(RE::InputEvent*)=nullptr;
using InputSource=RE::BSTEventSource<RE::InputEvent*>;
using InputFn=RE::BSEventNotifyControl(*)(RE::PlayerControls*,RE::InputEvent* const*,InputSource*);
inline REL::Relocation<InputFn> originalInput;
inline std::atomic_uint routedDraw=0,suppressedDraw=0;
inline bool readyWeaponInput(RE::ButtonEvent* button){
 if(button->GetDevice()==RE::INPUT_DEVICE::kGamepad&&hazeHardware::macro(button)==reloadKey.load())return false;
 auto mapping=drawMapping();auto target=swappedDraw.load();auto reload=reloadKey.load();
 bool routeSwap=swapped.load()&&mapping&&mapping->inputKey==originalDraw.load();   // the unchanged game mapping
 const auto route=ufg::routeDraw(routeSwap,true,button->GetDevice()==RE::INPUT_DEVICE::kKeyboard,true,
     button->GetIDCode(),target,reload,button->QUserEvent()=="Ready Weapon");
 return route==ufg::DrawRoute::draw||(route==ufg::DrawRoute::unchanged&&button->QUserEvent()=="Ready Weapon");
}
inline bool readyWeaponBatch(RE::InputEvent* events){
 for(auto e=events;e;e=e->next)if(auto b=e->AsButtonEvent();b&&b->IsDown()&&readyWeaponInput(b))return true;
 return false;
}
// (1.0, S2): routeInput - no exception leaves the hook (HookGuard.h); calls the game function on through forwardRouteInput
inline thread_local hazeHook::Forward<RE::BSEventNotifyControl>* routeInputGuard=nullptr;
inline RE::BSEventNotifyControl forwardRouteInput(RE::PlayerControls* controls,RE::InputEvent* const* events,InputSource* source){return hazeHook::mark<RE::BSEventNotifyControl>(routeInputGuard,originalInput(controls,events,source));}
inline RE::BSEventNotifyControl routeInputBody(RE::PlayerControls* controls,RE::InputEvent* const* events,InputSource* source){
 if(hazeDiagOn()&&events){   // M6 (test): every Ready Weapon press as PlayerControls receives it
  static unsigned logs=0;
  for(auto e=*events;e;e=e->next)if(auto b=e->AsButtonEvent();b&&b->IsDown()&&logs<80){
   const bool ready=b->QUserEvent()=="Ready Weapon";
   if(!ready&&b->GetIDCode()!=swappedDraw.load()&&b->GetIDCode()!=reloadKey.load()&&b->GetIDCode()!=originalDraw.load())continue;
   ++logs;auto p=RE::PlayerCharacter::GetSingleton();auto c=RE::PlayerControls::GetSingleton();
   SKSE::log::info("Haze draw diag: key={} event='{}' gameplay={} swapped={} drawKey={} reloadKey={} weaponState={} blockPlayerInput={} fighting={} thread={}",
    b->GetIDCode(),b->QUserEvent().c_str(),gameplayInputAllowed&&gameplayInputAllowed(),swapped.load(),swappedDraw.load(),reloadKey.load(),
    p?static_cast<unsigned>(p->GetWeaponState()):99u,c&&c->blockPlayerInput,RE::ControlMap::GetSingleton()&&RE::ControlMap::GetSingleton()->IsFightingControlsEnabled(),GetCurrentThreadId());
  }
 }
 if(!events||!gameplayInputAllowed||!gameplayInputAllowed())return forwardRouteInput(controls,events,source);
 auto mapping=drawMapping();auto target=swappedDraw.load();auto reload=reloadKey.load();
 bool routeSwap=swapped.load()&&mapping&&mapping->inputKey==originalDraw.load();   // the unchanged game mapping
 // Change only the symbolic action seen by PlayerControls. Raw scan codes,
 // press/hold/release timings and the original handler chain remain intact.
 // Restore shared events before other input sinks receive them.
 struct Restore {
  std::vector<std::pair<RE::ButtonEvent*,RE::BSFixedString>> changed;
  ~Restore(){for(auto i=changed.rbegin();i!=changed.rend();++i)i->first->SetUserEvent(i->second);}
 } restore;
 for(auto event=*events;event;event=event->next){
  auto button=event->AsButtonEvent();if(!button)continue;
  auto route=ufg::routeDraw(routeSwap,true,button->GetDevice()==RE::INPUT_DEVICE::kKeyboard,true,button->GetIDCode(),target,reload,button->QUserEvent()=="Ready Weapon");
  if(route==ufg::DrawRoute::unchanged)continue;
  restore.changed.emplace_back(button,button->QUserEvent());
  if(route==ufg::DrawRoute::draw){
   if(button->IsDown()&&++routedDraw<=20)HAZE_DIAG_INFO("Draw input routed key={} prior={} -> Ready Weapon",target,button->QUserEvent().c_str());
   button->SetUserEvent(RE::BSFixedString("Ready Weapon"));
  }else{
   if(button->IsDown()&&++suppressedDraw<=20)HAZE_DIAG_INFO("Reload key stale Ready Weapon action suppressed key={}",reload);
   button->SetUserEvent(RE::BSFixedString());
  }
 }
 // Inspect Ready Weapon after the swap has resolved, before ANY primary up in
 // this batch reaches PlayerControls. The raw event order may put up first.
 if(inputBegin)inputBegin(*events);
 for(auto event=*events;event;event=event->next){
  auto button=event->AsButtonEvent();if(!button)continue;
  if(inputOverride&&inputOverride(button)){restore.changed.emplace_back(button,button->QUserEvent());button->SetUserEvent(RE::BSFixedString());}
 }
 return forwardRouteInput(controls,events,source);
}
inline RE::BSEventNotifyControl routeInput(RE::PlayerControls* controls,RE::InputEvent* const* events,InputSource* source){return hazeHook::run<RE::BSEventNotifyControl>("routeInput",routeInputGuard,[&]{return routeInputBody(controls,events,source);},[&]{return originalInput(controls,events,source);});}
inline void installDrawInput(){
 // SE/AE: first base is BSTEventSink<InputEvent*>, ProcessEvent slot 1.
 REL::Relocation<std::uintptr_t> table{RE::VTABLE_PlayerControls[0]};
 originalInput=table.write_vfunc(hazeRuntime::slot::eventSink,routeInput);
 SKSE::log::info("Draw/reload PlayerControls input routing installed");
}
}
