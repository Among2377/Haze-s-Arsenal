#pragma once
#include "../../shared/HazeText.h"
#include "LocationalDebugPolicy.h"
#include "HudBridge.h"
#include <atomic>
#include <chrono>
#include <format>
#include <mutex>

namespace hazeLocation::debug {
inline std::atomic_bool enabled=false;
inline std::atomic_bool displayAllowed=false;
inline std::atomic_uint64_t generation=1,nextShell=1;
inline std::uint64_t observedGeneration=0;
inline Mailbox mailbox;
inline std::recursive_mutex mailboxMutex;
inline bool displayed=false;
inline double now(){return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();}
inline void invalidate()noexcept{displayAllowed=false;generation.fetch_add(1,std::memory_order_relaxed);}
inline void setEnabled(bool on)noexcept{if(enabled.exchange(on)!=on)invalidate();}
inline void synchronize(){
 const auto epoch=generation.load(std::memory_order_relaxed);
 if(epoch!=observedGeneration){mailbox.reset();observedGeneration=epoch;}
}
inline bool canDisplay(){return displayAllowed.load(std::memory_order_acquire);}
inline bool reserveSample(){
 if(!enabled.load(std::memory_order_relaxed)||!canDisplay())return false;
 std::scoped_lock guard(mailboxMutex);
 synchronize();return mailbox.reserveSample(now());
}
inline void sample(Sample data){
 if(!enabled.load(std::memory_order_relaxed)||!canDisplay())return;
 std::scoped_lock guard(mailboxMutex);
 synchronize();mailbox.sample(data,now());
}
inline void count(std::uint64_t shell,std::uint32_t victim,unsigned index,Region region){
 if(!enabled.load(std::memory_order_relaxed)||!canDisplay())return;
 std::scoped_lock guard(mailboxMutex);
 synchronize();mailbox.count(shell,victim,index,region,now());
}
inline void clearDisplay(){
 if(displayed&&hud::api&&hud::view&&hud::domReady.load())hud::api->InteropCall(hud::view,"ufgLocationDebugClear","");
 displayed=false;
}
inline void tick(bool allowed){
 std::scoped_lock guard(mailboxMutex);
 // One cheap OFF branch in the existing player update. No additional hook,
 // worker, timer, Papyrus event or retained callback is installed.
 if(!enabled.load(std::memory_order_relaxed)){
  displayAllowed=false;
  if(displayed){clearDisplay();mailbox.reset();}return;
 }
 synchronize();
 displayAllowed=allowed&&hud::available()&&hud::shown;
 if(!canDisplay()){clearDisplay();if(mailbox.pending)mailbox.reset();return;}
 if(!mailbox.pending)return;
 const double time=now();std::string text;
 if(auto shell=mailbox.takeShell(time)){
  text=HZT("[샷건 부위] ");bool any=false;
  for(auto region:{Region::head,Region::neck,Region::torso,Region::arms,Region::legs,Region::unknown}){
   auto n=shell->counts[static_cast<unsigned>(region)];if(!n)continue;
   if(any)text+=" / ";any=true;text+=HZT(bodyName(region).data());text+=' ';text+=std::to_string(n);
  }
 }else if(auto s=mailbox.takeSample(time)){
  text=HZF("[명중 부위] {} | {} · {} | {}",HZT(bodyName(s->region).data()),HZT(className(s->cls).data()),s->silver?HZT("은탄"):HZT("일반탄"),HZT(armorName(s->armor).data()));
 }
 if(text.empty())return;
 const auto data="{\"text\":"+ufg::jsonString(text)+",\"ttl\":1800}";
 hud::api->InteropCall(hud::view,"ufgLocationDebug",data.c_str());displayed=true;
}
}
