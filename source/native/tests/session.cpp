#include "../../shared/SessionPolicy.h"
#include <cstdlib>
#include <iostream>
#include <limits>
static unsigned checks=0;
static void check(bool ok,const char* message){++checks;if(!ok){std::cerr<<message<<'\n';std::exit(1);}}
int main(){
    using namespace hazeSession;
    check(!loadCompleted(true,0),"failed save must not start Main or SmoothCam");
    check(loadCompleted(true,1),"successful save starts both sessions");
    check(!loadCompleted(true,2),"unknown load result fails closed");
    check(loadCompleted(false,0)&&loadCompleted(false,0x123400),"new game data is a quest pointer, not a load result");
    unsigned actions=0;std::uint64_t session=7;bool running=true;
    const auto oldInput=session,oldEquip=session;
    auto dispatch=[&](std::uint64_t token){if(acceptsQueuedEvent(running,token,session))++actions;};
    dispatch(oldInput);check(actions==1,"ordinary same-session input still runs");
    running=false;++session;
    dispatch(oldInput);dispatch(oldEquip);check(actions==1,"preload discards queued attack and equipment work");
    running=loadCompleted(true,0);
    dispatch(oldInput);check(!running&&actions==1,"failed load remains inactive");
    running=loadCompleted(true,1);
    dispatch(oldInput);dispatch(oldEquip);check(actions==1,"postload cannot revive previous-save work");
    dispatch(session);check(actions==2,"fresh input after successful load still runs");
    ++session;dispatch(oldEquip);check(actions==2,"revert invalidates older equipment work");
    // Startup intent retries transient readiness rather than replaying subsystem initialization.
    StartupRetry retry;
    check(retry.poll(1,0)==StartupRetry::Poll::idle,"no intent before a successful load");
    retry.request(10,false,100);
    check(retry.pending&&!retry.newGame&&retry.attempts==0,"successful save arms one intent");
    check(retry.poll(10,100)==StartupRetry::Poll::attempt&&retry.attempts==1,"first attempt is immediate");
    check(retry.poll(10,100.24)==StartupRetry::Poll::waiting,"early update does not retry every frame");
    check(retry.poll(10,100.25)==StartupRetry::Poll::attempt&&retry.attempts==2,"missing player can retry");
    check(retry.poll(10,100.74)==StartupRetry::Poll::waiting,"second retry uses backoff");
    check(retry.poll(10,100.75)==StartupRetry::Poll::attempt&&retry.attempts==3,"later readiness is attempted");
    check(!retry.complete(9)&&retry.pending,"stale task cannot consume newer startup");
    check(retry.complete(10)&&!retry.pending,"ready session consumes startup exactly once");
    check(!retry.complete(10)&&retry.poll(10,101)==StartupRetry::Poll::idle,"finished session is never initialized twice");
    retry.request(11,true,200);check(retry.newGame,"new game intent retains its quest semantics");
    retry.cancel();check(retry.poll(11,201)==StartupRetry::Poll::idle,"preload/revert/menu cancellation invalidates intent");
    retry.request(12,false,200);
    check(retry.poll(13,200)==StartupRetry::Poll::idle&&!retry.pending,"session replacement rejects old startup");
    retry.request(14,false,300);
    unsigned attempts=0,logs=0;
    for(unsigned quarter=0;quarter<=480;++quarter){
        const auto result=retry.poll(14,300+quarter*.25);
        if(result==StartupRetry::Poll::attempt){++attempts;logs+=retry.logAttempt()?1u:0u;}
    }
    check(!retry.pending&&attempts<=StartupRetry::maxAttempts&&attempts>2,"persistent missing forms stop within120seconds");
    check(logs<=10,"persistent readiness diagnostics are bounded");
    check(retry.poll(14,1000)==StartupRetry::Poll::idle,"exhausted startup does not silently restart");
    retry.request(15,false,500);
    check(retry.poll(15,620)==StartupRetry::Poll::expired&&!retry.pending,"long frame expires rather than restarting old game");
    retry.request(16,false,700);
    check(retry.poll(16,699)==StartupRetry::Poll::waiting&&retry.attempts==0,"clock reversal cannot retry early");
    retry.request(0,false,0);check(!retry.pending,"zero epoch is never a valid owner");
    retry.request(17,false,std::numeric_limits<double>::quiet_NaN());check(!retry.pending,"invalid startup time fails closed");
    retry.request(18,false,800);
    check(retry.poll(18,std::numeric_limits<double>::infinity())==StartupRetry::Poll::waiting&&retry.attempts==0,"nonfinite clock cannot spin retries");
    std::cout<<"PASS: "<<checks<<" failed-load, queued-event and bounded startup lifecycle checks\n";
}
