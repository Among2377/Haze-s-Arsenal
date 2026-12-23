#include "../../shared/MainThreadPolicy.h"
#include "../../shared/SessionPolicy.h"
#include <cassert>
#include <iostream>
#include <thread>

static unsigned checks=0;
static void check(bool ok){++checks;assert(ok);}
int main(){
 using hazeThread::MainThreadIdentity;
 constexpr std::uint32_t delivery=41608,engine=41760;
 MainThreadIdentity identity;
 // Reported failure: DataLoaded's thread A must never own engine callbacks B.
 check(identity.expected(engine)==engine);
 check(!identity.accepts(delivery,engine));
 check(identity.accepts(engine,engine));
 check(!identity.accepts(0,engine));
 check(!identity.observePlayerUpdate(delivery,engine));
 check(identity.expected(0)==0); // a rejected worker cannot poison fallback
 check(identity.observePlayerUpdate(engine,engine));
 hazeSession::StartupRetry startup;
 startup.request(7,false,10);
 unsigned starts=0;
 const auto pump=[&](std::uint32_t current,double now){
  if(!identity.accepts(current,engine))return;
  if(startup.poll(7,now)==hazeSession::StartupRetry::Poll::attempt&&startup.complete(7))++starts;
 };
 pump(delivery,10);check(starts==0&&startup.pending&&startup.attempts==0);
 pump(engine,10.1);check(starts==1&&!startup.pending);
 pump(engine,11);check(starts==1);
 // Unknown engine ID never falls back to a message, input, graph or VM call.
 MainThreadIdentity unknown;
 check(!unknown.accepts(delivery,0)&&unknown.expected(0)==0);
 check(!unknown.accepts(engine,0));
 check(unknown.observePlayerUpdate(engine,0));
 check(unknown.accepts(engine,0)&&!unknown.accepts(delivery,0));
 check(!unknown.observePlayerUpdate(delivery,0));
 check(unknown.expected(0)==engine);
 // The engine may later publish its actual owner; it always beats fallback.
 check(unknown.expected(50000)==50000);
 check(!unknown.accepts(engine,50000)&&unknown.accepts(50000,50000));
 check(!unknown.accepts(delivery,50000));
 check(unknown.observePlayerUpdate(50000,50000));
 check(unknown.expected(0)==50000&&!unknown.accepts(engine,0));
 MainThreadIdentity concurrent;
 std::thread producer([&]{concurrent.observePlayerUpdate(engine,0);});producer.join();
 check(concurrent.expected(0)==engine&&concurrent.accepts(engine,0));
 check(!concurrent.accepts(delivery,0));
 std::cout<<checks<<" engine-main-thread identity checks passed\n";
}
