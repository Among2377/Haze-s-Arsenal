#pragma once
#include <atomic>
#include <cstdint>

namespace hazeThread {
// Message-delivery threads are not ownership evidence. The engine's Win32
// thread ID is authoritative; only a known player-update entry may provide a
// fallback while the engine ID is temporarily unavailable.
class MainThreadIdentity {
 std::atomic_uint32_t playerUpdateThread{0};
public:
 static constexpr std::uint32_t resolve(std::uint32_t engine,std::uint32_t update){return engine?engine:update;}
 std::uint32_t expected(std::uint32_t engine)const{return resolve(engine,playerUpdateThread.load(std::memory_order_acquire));}
 bool accepts(std::uint32_t current,std::uint32_t engine)const{
  const auto owner=expected(engine);return current&&owner&&current==owner;
 }
 bool observePlayerUpdate(std::uint32_t current,std::uint32_t engine){
  if(!current)return false;
  if(engine){
   if(current!=engine)return false;
   if(playerUpdateThread.load(std::memory_order_acquire)!=engine)
    playerUpdateThread.store(engine,std::memory_order_release);
   return true;
  }
  const auto known=playerUpdateThread.load(std::memory_order_acquire);
  if(known)return known==current;
  std::uint32_t empty=0;
  playerUpdateThread.compare_exchange_strong(empty,current,std::memory_order_acq_rel,std::memory_order_acquire);
  return playerUpdateThread.load(std::memory_order_acquire)==current;
 }
};
}
