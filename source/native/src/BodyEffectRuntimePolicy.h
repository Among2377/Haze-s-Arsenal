#pragma once
#include "BodyEffectPolicy.h"
#include <atomic>
#include <memory>

// Optional-effects lifetime only. No gameplay thread gate or damage changes.
namespace hazeEffects {
constexpr bool castingState(unsigned value,unsigned charging,unsigned casting){return value==charging||value==casting;}
constexpr bool runtimeModeSupported(const Spec& s){return !timed(s.kind)||s.stack==Stack::refresh||s.stack==Stack::strongest;}
inline float replacementMagnitude(Stack mode,float ownedRequested,float incoming){
 if(!std::isfinite(incoming)||incoming<=0)return std::numeric_limits<float>::quiet_NaN();
 if(mode==Stack::refresh)return incoming;
 if(mode==Stack::strongest)return std::isfinite(ownedRequested)&&ownedRequested>incoming?ownedRequested:incoming;
 return std::numeric_limits<float>::quiet_NaN(); // additive timed effects await a verified owned-stack implementation
}
class WorkGate {
 std::atomic_uint64_t epoch{1};std::atomic_bool accepting{false};std::atomic_uint32_t pending{0};
public:
 using Token=std::uint64_t;
 Token token()const{return accepting.load(std::memory_order_acquire)?epoch.load(std::memory_order_acquire):0;}
 bool valid(Token value)const{return value&&accepting.load(std::memory_order_acquire)&&value==epoch.load(std::memory_order_acquire);}
 void cancelPending(){epoch.fetch_add(1,std::memory_order_acq_rel);}
 void suspend(){accepting.store(false,std::memory_order_release);cancelPending();}
 void resume(){cancelPending();accepting.store(true,std::memory_order_release);}
 std::uint32_t count()const{return pending.load(std::memory_order_acquire);}
 bool reserve(Token value,std::uint32_t limit){
  if(!valid(value))return false;auto count=pending.load(std::memory_order_relaxed);
  while(count<limit){if(pending.compare_exchange_weak(count,count+1,std::memory_order_acq_rel)){
   if(valid(value))return true;release();return false;
  }}return false;
 }
 void release(){pending.fetch_sub(1,std::memory_order_acq_rel);} // exactly one owning Lease per successful reservation
 struct Lease {
  WorkGate& gate;Token value;
  Lease(WorkGate& owner,Token token):gate(owner),value(token){}
  ~Lease(){gate.release();}
  Lease(const Lease&)=delete;Lease& operator=(const Lease&)=delete;
 };
 std::shared_ptr<Lease> hold(Token value,std::uint32_t limit){
  if(!reserve(value,limit))return {};
  try{return std::make_shared<Lease>(*this,value);}catch(...){release();return {};}
 }
};
}
