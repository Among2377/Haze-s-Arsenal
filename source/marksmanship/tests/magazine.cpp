#include "../../native/src/MagazineBank.h"
#include "../../native/src/HudModel.h"
#include "../../native/src/CombatPolicy.h"
#include <iostream>
#include <cstdlib>
unsigned checks=0;
void check(bool pass,const char* name){++checks;if(!pass){std::cerr<<name<<'\n';std::exit(1);}}
int main(){
    ufg::Magazine m;m.capacity=30;m.overflowLimit=5;m.loaded=35;
    check(ufg::hudRounds(m.loaded,300,m.capacity,m.overflowLimit)==35,"HUD keeps 35/30");
    check(ufg::hudRounds(35,32,30,5)==32,"HUD limited by real inventory");
    m.restore(35,1000,0,false);check(m.loaded==35,"save restore while still equipped retains overflow");
    auto token=m.request(300,.1);check(token!=0&&m.authorize(token)&&m.loaded==34,"overflow ammunition can fire");
    check(m.finish(token,1),"real ammunition still consumed once");
    m.cooldown=0;token=m.request(300,.1);m.authorize(token);m.unequip();
    check(m.loaded==33&&m.discardOverflowOnFinish,"unequip during authorized shot waits for transaction");
    check(m.finish(token,1)&&m.loaded==30&&!m.discardOverflowOnFinish,"shot settles before overflow is discarded");
    m.unequip();check(m.loaded==30,"fists/melee unequip trims only surplus");
    m.loaded=28;m.unequip();check(m.loaded==28,"unequip never refills 28/30");
    m.loaded=0;m.unequip();check(m.loaded==0,"unequip never creates ammunition");
    m.loaded=35;m.cancel();check(m.loaded==35,"holster/reload cancel alone does not trim surplus");
    std::array<ufg::Magazine,2> bank{};std::size_t active=0;
    bank[1].loaded=7;bank[1].capacity=15;
    check(ufg::selectMagazine(m,bank,active,1)&&bank[0].loaded==30&&m.loaded==7,"switch discards only old weapon surplus");
    check(ufg::selectMagazine(m,bank,active,0)&&m.loaded==30,"switch back does not resurrect bonus");
    m.overflowLimit=0;m.restore(35,1000,0,false);check(m.loaded==30,"without patch original cap remains");
    m.overflowLimit=10;m.loaded=20;check(m.startReload(300,1),"normal reload can start");
    m.attached=m.ended=true;m.elapsed=1;check(m.complete(300)&&m.loaded==30,"ordinary reload never fills overflow automatically");
    m.loaded=40;check(!m.refillUpToCapacity(300,5)&&m.loaded==40,"Endless cannot truncate Casket overflow");
    m.loaded=23;check(m.refillUpToCapacity(300,3)&&m.loaded==26,"Endless refills ordinary magazine");
    m.loaded=29;check(m.refillUpToCapacity(300,5)&&m.loaded==30,"Endless creates no new overflow");
    m.loaded=40;check(!m.refillUpToCapacity(35,5)&&m.loaded==35,"real inventory still limits overflow");
    m.loaded=40;int inventory=300;unsigned fired=0;
    for(int i=0;i<41;++i){m.cooldown=0;auto t=m.request(inventory,.1);if(!t)break;check(m.authorize(t),"authorize overflow shot");--inventory;check(m.finish(t,1),"one actual round per overflow shot");++fired;}
    check(fired==40&&m.loaded==0&&inventory==260,"Casket 40/30 actually fires forty times without reload");
    ufg::Recoil a,b;a.heat=b.heat=1;a.pending=b.pending=.5;
    const auto da=a.step(.1),db=b.step(.1,1.5);
    check(std::abs(da-db)<.00001&&b.heat<a.heat,"rooted boosts heat recovery without speeding camera kick");
    std::cout<<"PASS: "<<checks<<" magazine/recoil checks\n";
}
