#include "../../marksmanship/src/ProcNotices.h"
#include "../../marksmanship/src/ProcLabels.h"
#include "../../marksmanship/src/PerkPolicy.h"
#include "../../native/src/Magazine.h"
#include <iostream>
#include <cstdlib>
using namespace haze::marksmanship;
unsigned checks=0;
void check(bool b){++checks;if(!b){std::cerr<<"Proc check failed "<<checks<<'\n';std::exit(1);}}
int main(){
    ProcNotices n;n.add(40);n.add(74);n.add(40);n.add(77);n.add(86);
    auto out=n.take(0);check(out[0].id==40&&out[0].count==2);check(out[1].id==74&&out[2].id==77);check(n.size==1);
    check(n.take(.1)[0].count==0);check(n.take(1.5)[0].id==86);
    n.add(0);n.add(192);check(n.size==0);
    for(int i=0;i<100000;++i)n.add(111);
    check(n.size==1&&n.take(3)[0].count==100000);
    for(unsigned i=1;i<192;++i)n.add(i);
    unsigned drained=0;double time=4.5;
    while(n.size){for(auto e:n.take(time))drained+=e.count;time+=1.5;}
    check(drained==191);n={};check(n.size==0&&n.take(0)[0].count==0);
    unsigned labels=0;for(auto text:procLabels)labels+=!text.empty();check(labels==22); // Desperado end notice removed; active row only. +191 bipod
    check(procLabels[191]=="양각대 효과 적용 중");
    check(procLabels[2].empty()&&procLabels[112]=="데스페라도 적용 중"&&procLabels[15]=="서서 쏴 앉아 쏴가 적용 중입니다.");
    check(procLabels[10]=="DMR 3연속 탄환 적중");
    for(auto id:{38,108,159,47,144,155,157})check(procLabels[id].empty());
    check(procLabels[91]=="긴급 회피가 발동되었습니다.");
    check(procLabels[106]=="은밀 기동이 발동되었습니다.");
    for(int bonus:{5,7,10}){
        ufg::Magazine m;m.capacity=30;m.overflowLimit=bonus;m.loaded=20;
        check(m.startReload(300,1));m.elapsed=1;m.attached=m.ended=true;
        check(m.complete(300));m.loaded=casketReloadTarget(300,30,bonus);
        check(m.loaded==30+bonus);
        check(!m.complete(300)); // duplicate graph event cannot invoke perk again
        check(!m.startReload(300,1)); // at/above capacity cannot reload repeatedly
        for(int i=0;i<100;++i){m.loaded=casketReloadTarget(300,30,bonus);check(m.loaded==30+bonus);}
        m.loaded=casketReloadTarget(32,30,bonus);check(m.loaded==32);
        m.unequip();check(m.loaded==30);
    }
    double expires=refreshedDodgeExpiry(10);check(expires==13);
    expires=refreshedDodgeExpiry(12);check(expires==15); // refreshed, not 16/stacked
    check(refreshedDodgeExpiry(20)==23);
    std::cout<<"PASS: "<<checks<<" notice allowlist, batching, nonstacking Casket and dodge-duration checks\n";
}
