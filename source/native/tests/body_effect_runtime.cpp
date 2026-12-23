#include "BodyEffectRuntimePolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <thread>
#include <vector>
int main(){
 using namespace hazeEffects;
 for(unsigned state=0;state<=9;++state)assert(castingState(state,5,6)==(state==5||state==6));
 Spec timedSpec;timedSpec.kind=Kind::slow;timedSpec.stack=Stack::add;assert(!runtimeModeSupported(timedSpec));
 timedSpec.stack=Stack::refresh;assert(runtimeModeSupported(timedSpec));timedSpec.stack=Stack::strongest;assert(runtimeModeSupported(timedSpec));
 assert(replacementMagnitude(Stack::strongest,40,10)==40);
 assert(replacementMagnitude(Stack::strongest,20,30)==30);
 assert(replacementMagnitude(Stack::refresh,40,10)==10);
 assert(std::isnan(replacementMagnitude(Stack::add,20,30)));
 assert(std::isnan(replacementMagnitude(Stack::refresh,40,std::numeric_limits<float>::infinity())));
 assert(replacementMagnitude(Stack::refresh,100,1e-30f)==1e-30f); // no strength-to-stack ratio or lround
 WorkGate work;assert(work.token()==0&&!work.hold(0,64));
 work.resume();const auto token=work.token();assert(work.valid(token));
 auto a=work.hold(token,2);auto b=work.hold(token,2);assert(a&&b&&work.count()==2&&!work.hold(token,2));
 auto copy=a;work.suspend();assert(!work.valid(token)&&work.count()==2);a.reset();assert(work.count()==2);copy.reset();assert(work.count()==1);
 work.resume();const auto next=work.token();assert(next!=token&&!work.valid(token));
 b.reset();assert(work.count()==0);assert(!work.hold(token,2));
 auto c=work.hold(next,1);assert(c&&work.count()==1);work.cancelPending();assert(!work.valid(next)&&work.count()==1);c.reset();assert(work.count()==0);
 std::vector<std::shared_ptr<WorkGate::Lease>> destroyedWithoutExecution;
 const auto fresh=work.token();for(unsigned i=0;i<64;++i)destroyedWithoutExecution.push_back(work.hold(fresh,64));
 assert(work.count()==64&&!work.hold(fresh,64));work.suspend();destroyedWithoutExecution.clear();assert(work.count()==0);
 work.resume();const auto concurrent=work.token();std::vector<std::thread> threads;
 for(unsigned i=0;i<8;++i)threads.emplace_back([&]{for(unsigned j=0;j<2000;++j){auto lease=work.hold(concurrent,64);assert(work.count()<=64);}});
 for(auto& thread:threads)thread.join();assert(work.count()==0);
 std::cout<<"body_effect_runtime: exact-state/unsupported-add/replacement-magnitude/lifetime/capacity/destruction/concurrent reservations passed\n";
}
