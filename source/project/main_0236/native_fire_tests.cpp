#include "../../native/src/NativeFirePolicy.h"
#include "../../native/src/Magazine.h"
#include "../../native/src/ShotAccounting.h"
#include "../../native/src/FireMailbox.h"
#include "../../native/src/FireTiming.h"
#include <cstdlib>
#include <iostream>
#include <random>
#include <limits>
unsigned checks=0;
void check(bool value,const char* why){++checks;if(!value){std::cerr<<"FAIL "<<why<<'\n';std::exit(1);}}
struct Fixture {
    ufg::Magazine mag;ufg::ShotReceipt proof;ufg::FireMailbox mailbox;
    int stock=20,calls=0,repairs=0;bool invoked=false;
    Fixture(){mag.capacity=mag.loaded=20;}
    void shot(bool launch,bool engineConsumes,bool valid=true){
        auto t=mag.request(stock,.125,true);check(t!=0,"request fixture shot");
        if(!valid){mag.invalidateUnstarted();return;}
        int before=stock;check(mag.authorize(t),"authorize once");
        proof.begin(t,1,2);++calls;invoked=true;
        if(launch)proof.observe(1,2);
        if(engineConsumes)--stock;
        if(ufg::repairMissingConsumption(true,true,proof.confirmed(t),before-stock,0,stock)){--stock;++repairs;}
        mag.finish(t,before-stock);
    }
};
int main(){
    for(int mask=0;mask<16;++mask){
        bool verified=mask&1,main=mask&2,defer=mask&4,actor=mask&8;
        bool allowed=ufg::canUseImmediateFire(verified,main,defer,actor);
        if(allowed)check(verified&&main&&!defer&&actor,"no unknown ABI or unsafe engine context");
        if(mask!=11)check(!allowed,"every missing prerequisite falls back BEFORE invocation");
        else check(allowed,"verified main thread can use immediate engine callback");
    }
    Fixture normal;normal.shot(true,true);check(normal.calls==1&&normal.repairs==0&&normal.stock==19&&normal.mag.loaded==19&&normal.mag.shots==1,"engine consumption never doubled");
    Fixture missing;missing.shot(true,false);check(missing.calls==1&&missing.repairs==1&&missing.stock==19&&missing.mag.loaded==19&&missing.mag.shots==1,"proven projectile repairs only its one missing round");
    Fixture failed;failed.shot(false,false);check(failed.invoked&&failed.calls==1&&failed.repairs==0&&failed.stock==20&&failed.mag.fault,"failed invocation faults, no retry or guessed consumption");
    failed.mag.advance(.5);check(!failed.mag.request(20,.125,true),"failed invocation cannot issue a fallback duplicate");
    Fixture canceled;canceled.shot(true,true,false);check(!canceled.invoked&&!canceled.mag.pending&&canceled.mag.loaded==20,"pre-authorization cancellation never fires");
    Fixture last;last.mag.loaded=last.stock=1;last.shot(true,false);last.mag.advance(1);check(!last.mag.request(0,.125,true)&&last.calls==1&&last.mag.loaded==0,"last round remains one transaction");
    ufg::Magazine gate;gate.loaded=10;gate.reloading=true;check(!gate.request(10,.1,true),"reload blocks immediate fire");gate.reloading=false;gate.needsCycle=true;check(!gate.request(10,.1,true),"bolt cycle blocks immediate fire");
    gate.needsCycle=false;auto t=gate.request(10,.1,true);check(t&&gate.authorize(t)&&!gate.authorize(t),"duplicate native/old bridge authorization rejected");check(!gate.request(10,.1,true),"no overlapping transactions");
    ufg::FireMailbox box;box.arm(1,t);box.clear();box.arm(2,t+1);box.publish(1,t);check(!box.take(2),"old save/bridge completion cannot finish current transaction");
    box.publish(2,t+1);check(box.take(2)==t+1&&!box.take(2),"fallback completion consumed once");
    // Same magazine scheduler, zero VM delay. Sweep frame rates and Overheat RPM.
    for(int fps:{12,18,24,30,40,60,120})for(double rpm:{420.,480.,660.,798.,900.,1200.}){
        ufg::Magazine m;m.loaded=m.capacity=100000;int shots=0;double now=0,lastTime=-100;
        for(int frame=0;frame<fps*60;++frame){
            double dt=1./fps;now+=dt;m.advance(dt);
            if(auto token=m.request(100000,60/rpm,true)){
                check(now-lastTime>=.5*60/rpm-1e-8,"no compressed catch-up burst");lastTime=now;
                check(m.authorize(token)&&m.finish(token,1),"immediate round completes in this frame");++shots;
                check(!m.request(100000,60/rpm,true),"no second shot in same frame");
            }
        }
        check(shots<=std::ceil(now*rpm/60)+1,"no sustained overspeed");
        check(shots<=fps*60,"one-shot-per-frame ceiling");
        if(60/rpm>=2./fps)check(std::abs(shots-rpm)<=2,"stable frame rate tracks target");
        check(m.shots==static_cast<unsigned>(shots)&&m.loaded==100000-shots,"count independent of completion latency");
    }
    ufg::Magazine m;m.loaded=m.capacity=100000;std::mt19937 rng(236);std::uniform_real_distribution<double> dt(.006,.09);
    for(int frame=0;frame<10000;++frame){
        m.advance(frame%137==0?.5:dt(rng));
        if(auto token=m.request(100000,.125,true)){m.authorize(token);m.finish(token,1);check(!m.request(100000,.125,true),"hitch never emits a multi-shot burst");}
        if(frame%73==0){m.stopCadence();check(m.frameRemainder==0,"release/menu breaks timing debt");}
    }
    ufg::FireTimingWindow timing;
    timing.record(1,1,125,0,1,0,1,true);timing.record(1,1.125,125,0,1,0,1,true);
    timing.record(1,1.45,125,50,220,120,50,false);
    auto s=timing.summary();check(s.count==2&&s.immediate==1&&s.slowest.intervalMs>324&&s.slowest.authorizeMs==50&&s.slowest.launchWaitMs==120&&!s.slowest.immediate,"slow interval retains same-shot stage evidence");
    for(int i=0;i<100;++i)timing.record(1,2+i*.125,125,0,1,0,1,true);
    s=timing.summary();check(s.count==64&&s.immediate==64&&s.maxIntervalMs<126,"bounded history removes stale outlier and route counts");
    timing.record(1,20,125,0,1,std::numeric_limits<double>::quiet_NaN(),1,true);check(timing.lastLaunch==0,"invalid timing breaks series");
    std::cout<<"PASS native fire contract and cadence checks="<<checks<<'\n';
}
