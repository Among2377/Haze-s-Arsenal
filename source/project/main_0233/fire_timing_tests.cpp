#include "../../native/src/Magazine.h"
#include "../../native/src/FireMailbox.h"
#include "../../native/src/FireTiming.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <random>
#include <vector>
unsigned checks=0;
void check(bool ok,const char* message){++checks;if(!ok){std::cerr<<"FAIL: "<<message<<'\n';std::exit(1);}}
// Exact 0.23.2 scheduling rules, used only for before/after simulation.
struct OldTiming {
    double cooldown=0,remainder=0;bool continuous=false,pending=false;
    void advance(double dt){remainder=cooldown>0&&dt<=.05?std::max(0.,dt-cooldown):0;cooldown=std::max(0.,cooldown-dt);if(cooldown<1e-9)cooldown=0;}
    bool request(double interval){if(pending||cooldown>0)return false;cooldown=interval-(continuous?std::min(remainder,interval*.5):0);continuous=true;remainder=0;pending=true;return true;}
};
struct Result{int old=0,current=0;};
Result simulate(const std::vector<double>& frames,double rpm,double completionDelay=0){
    ufg::Magazine m;m.capacity=m.loaded=1000000;OldTiming old;
    Result r;double now=0,last=-100,done=0,oldDone=0;
    for(auto dt:frames){
        now+=dt;
        if(m.pending&&now+1e-9>=done)check(m.finish(m.pending,1),"single shot completion");
        if(old.pending&&now+1e-9>=oldDone)old.pending=false;
        m.advance(dt);old.advance(dt);
        if(auto token=m.request(1000000,60/rpm,true)){
            check(now-last>=.5*60/rpm-1e-8,"no shorter than half-interval correction");
            check(m.authorize(token)&&!m.authorize(token),"exactly one magazine round per authorization");
            done=now+completionDelay;last=now;++r.current;
        }
        if(old.request(60/rpm)){++r.old;oldDone=now+completionDelay;}
    }
    check(r.current<=std::ceil(now*rpm/60)+1,"no sustained overspeed or accumulated burst");
    check(m.loaded==1000000-r.current,"magazine count matches emitted shots");
    return r;
}
int main(){
    for(int fps:{12,15,18,20,24,30,40,60,120,144})for(double rpm:{420.,480.,600.,660.,798.,900.,1200.}){
        auto r=simulate(std::vector<double>(fps*60,1./fps),rpm);
        std::cout<<"SIM fps="<<fps<<" target="<<rpm<<" old="<<r.old<<" current="<<r.current<<'\n';
        check(r.current>=r.old,"fixed-rate quantization does not regress");
        if(60/rpm>=2./fps)check(std::abs(r.current-rpm)<=2,"tracks target within physical correction limit");
    }
    for(int fps:{18,30,60})for(double latency:{.03,.08,.12,.2,.5}){
        auto r=simulate(std::vector<double>(fps*60,1./fps),480,latency);
        std::cout<<"DELAY fps="<<fps<<" latency="<<latency<<" old="<<r.old<<" current="<<r.current<<'\n';
        check(r.current<=std::ceil(60/latency)+1,"one pending VM transaction limits throughput");
    }
    std::mt19937 rng(233);std::uniform_real_distribution<double> jitter(.006,.09);
    std::vector<double> frames;for(int i=0;i<10000;++i)frames.push_back(i%101==0?.25:jitter(rng));
    for(double rpm:{480.,660.,900.})simulate(frames,rpm,.05);

    ufg::Magazine m;m.capacity=m.loaded=100;auto t=m.request(100,.125,true);check(m.authorize(t),"start transaction");
    m.advance(.04);m.advance(.04);m.advance(.05);
    auto remainder=m.frameRemainder;check(remainder>.0049&&remainder<.0051,"boundary remainder captured");
    m.advance(.02);check(m.frameRemainder==remainder,"late callback retains boundary remainder only");
    check(!m.request(100,.125,true),"pending prevents overlap");m.finish(t,1);
    t=m.request(100,.125,true);check(std::abs(m.cooldown-.12)<1e-9,"late completion uses bounded frame remainder");
    m.authorize(t);m.advance(.06);m.advance(.07);m.advance(.06);m.advance(.06);
    check(m.frameRemainder==0&&!m.continuous,"long VM delay expires correction");
    m.finish(t,1);t=m.request(100,.125,true);check(m.cooldown==.125,"late transaction starts fresh cadence");
    m.authorize(t);m.finish(t,1);m.advance(.06);m.advance(.07);m.advance(.25);
    check(m.frameRemainder==0&&!m.continuous,"hitch drops all correction");
    m.stopCadence();t=m.request(100,.125,true);check(m.cooldown==.125,"new press cannot inherit old debt");m.authorize(t);m.finish(t,1);
    m.advance(.04);m.advance(.04);m.advance(.05);check(m.startReload(100,2),"reload starts after completed shot");
    check(m.frameRemainder==0&&!m.continuous,"reload clears cadence");m.cancel();
    m.restore(10,1,0,false);m.advance(std::numeric_limits<double>::infinity());m.advance(-1);m.advance(0);m.advance(std::numeric_limits<double>::quiet_NaN());
    check(m.cooldown==0&&m.frameRemainder==0,"invalid delta cannot poison timing");
    for(bool automatic:{false,true}){
        m.restore(1,1,0,false);t=m.request(1,.1,automatic);check(m.authorize(t),"last round authorizes");
        check(!m.request(0,.1,automatic),"no second pending last round");check(m.finish(t,1),"last round accounted");
        m.advance(.2);check(!m.request(0,.1,automatic),"empty magazine never fires");
    }
    m.restore(10,1,0,false);t=m.request(10,.1);m.authorize(t);m.finish(t,1);m.advance(.04);m.advance(.07);
    t=m.request(10,.1);check(m.cooldown==.1,"semi-auto minimum interval unchanged");m.authorize(t);m.finish(t,1);
    m.needsCycle=true;m.advance(1);check(!m.request(10,.1,true),"bolt cycle gate unchanged");
    m.restore(10,1,0,false);t=m.request(10,.1,true);m.authorize(t);check(!m.finish(t,0)&&m.fault,"unproven ammunition mismatch still faults");

    ufg::FireMailbox box;box.arm(1,1);check(!box.take(1),"no completion at frame start");
    box.publish(1,1);check(box.take(1)==1&&!box.take(1),"second poll receives completion exactly once");
    box.arm(2,2);box.publish(1,1);check(!box.take(2),"late old callback cannot finish new shot");

    ufg::FireTimingWindow timing;timing.record(1,1,125,10,30);timing.record(1,1.125,125,12,40);
    auto s=timing.summary();check(s.count==1&&s.intervalMs==125&&s.authorizeMs==12,"actual projectile interval recorded");
    timing.breakSeries();timing.record(1,100,125,1,2);check(timing.summary().count==1,"pause/reload gap excluded");
    for(int i=1;i<=100;++i)timing.record(1,100+i*.125,125,1,2);
    s=timing.summary();check(s.count==64&&s.intervalMs==125&&s.targetMs==125,"last 64 intervals bounded in memory");
    timing.record(2,120,100,1,2);check(timing.summary().count==0,"weapon change separates timing samples");
    timing.record(2,std::numeric_limits<double>::quiet_NaN(),100,1,2);check(timing.lastLaunch==0,"invalid launch clears series");
    std::cout<<"PASS fire timing checks="<<checks<<'\n';
}
