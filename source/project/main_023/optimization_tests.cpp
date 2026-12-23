#include "../../native/src/Magazine.h"
#include "../../native/src/FireMailbox.h"
#include <iostream>
#include <thread>
#include <vector>
#include <limits>
#include <cstdlib>
int checks=0;
void check(bool ok,const char* why){++checks;if(!ok){std::cerr<<"FAIL "<<why<<'\n';std::exit(1);}}
int simulate(int fps,double rpm,int delayed=0){
    ufg::Magazine m;m.capacity=m.loaded=1000000;int frame=0,issued=-1,shots=0;double last=-1;
    for(frame=0;frame<fps*60;++frame){
        if(m.pending&&frame-issued>=delayed){check(m.finish(m.pending,1),"transaction completed exactly once");}
        m.advance(1.0/fps);
        if(auto t=m.request(1000000,60/rpm,true)){
            check(frame>issued,"one launch per frame");check(m.authorize(t),"authorized once");check(!m.authorize(t),"duplicate authorize rejected");
            if(last>=0)check(double(frame)/fps-last>=.5*60/rpm-1e-8,"bounded cadence correction");
            issued=frame;last=double(frame)/fps;++shots;
        }
    }
    return shots;
}
int main(){
    ufg::FireMailbox box;
    box.arm(1,5);box.publish(0,5);box.publish(1,4);check(box.take(1)==0,"stale session and wrong token");
    box.publish(1,5);box.publish(1,5);check(box.take(1)==5&&box.take(1)==0,"duplicate receipt consumed once");
    box.arm(2,5);box.publish(1,5);check(box.take(2)==0,"same token across load");
    box.publish(2,5);box.clear();check(box.take(2)==0,"clear queued completion");
    for(unsigned i=1;i<=1000;++i){
        box.arm(i,100+i);
        std::thread old([&]{for(int n=0;n<10;++n)box.publish(i-1,99+i);});
        std::thread now([&]{box.publish(i,100+i);});old.join();now.join();
        check(box.take(i)==100+i,"concurrent stale publishers cannot overwrite receipt");
    }
    for(int fps:{30,60,120,144})for(double rpm:{420.,480.,600.,660.,798.,900.,1200.}){
        int shots=simulate(fps,rpm);std::cout<<fps<<" fps "<<rpm<<" rpm: "<<shots<<" shots/min\n";
        // At low FPS the physical one-shot-per-frame limit still applies.
        if(60/rpm>=2.0/fps)check(std::abs(shots-rpm)<=2,"continuous fire tracks requested RPM");
        check(shots<=rpm+2,"no sustained overspeed");
    }
    check(simulate(60,900,10)<=361,"VM delay never creates a catch-up burst");
    ufg::Magazine m;m.loaded=100;
    auto t=m.request(100,.075,true);m.authorize(t);m.finish(t,1);m.advance(.04);m.advance(.04);
    check(m.frameRemainder>0,"fractional frame captured");m.stopCadence();
    t=m.request(100,.075,true);check(m.cooldown==.075,"new trigger starts at full interval");m.authorize(t);m.finish(t,1);
    m.advance(.2);check(m.frameRemainder==0,"hitch discarded");m.request(100,.075,true);check(m.cooldown==.075,"no hitch catch-up");
    m.restore(20,100,0,false);m.advance(std::numeric_limits<double>::quiet_NaN());check(std::isfinite(m.cooldown),"NaN ignored");
    m.advance(.001);m.request(20,.1);check(m.cooldown==.1,"semi-auto interval unchanged");
    std::cout<<"PASS optimization checks="<<checks<<'\n';
}
