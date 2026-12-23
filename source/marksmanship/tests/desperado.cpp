#include "PerkPolicy.h"
#include "CenterNotices.h"
#include "ProcLabels.h"
#include "NoticePolicy.h"
#include "BallisticPolicy.h"
#include <iostream>
#include <cstdlib>
using namespace haze::marksmanship;
unsigned checks=0;
void check(bool value,const char* label){++checks;if(!value){std::cerr<<label<<'\n';std::exit(1);}}
int main(){
    for(int mode=0;mode<4;++mode){
        const auto channels=noticeChannels(mode);
        check(!engineProcNotice(112,channels),"Desperado never queues a non-retractable engine toast");
        check(engineProcNotice(74,channels)==channels.engine,"other persistent perk engine channel unchanged");
        check(engineProcNotice(40,channels)==channels.engine,"other instant perk engine channel unchanged");
        check(channels.center==(mode==0||mode==1),"center off/engine-only settings are respected, never forced on");
    }
    // Exercise the production Bloom and spreadAngles, including a pre-existing
    // bloom reserve, movement/crouch and nonzero hip/ADS base/max caps.
    for(unsigned rank=1;rank<=3;++rank)for(bool ads:{false,true})
    for(bool crouched:{false,true})for(bool moving:{false,true}){
        ufg::GunTuning tuning{.45f,1.3f,.65f,4.f,0.f,.7f,2.5f};
        ufg::Bloom bloom;bloom.amount=3.f;
        const float cone=bloom.fire(tuning,1,crouched,moving,ads?.3f:1,ads?.5f:1);
        check(cone>0,"control must have nonzero authored/bloom/stance spread");
        const auto normal=ufg::spreadAngles(.2f,.8f,cone,.9f,.3f);
        check(normal.first!=.2f||normal.second!=.8f,"control without effect deviates from aim");
        const float final=cone*3.f*desperadoConeMultiplier(true,WeaponClass::pistol,rank,true);
        auto perfect=ufg::spreadAngles(.2f,.8f,final,.9f,.3f);
        check(final==0&&perfect.first==.2f&&perfect.second==.8f,"every rank must zero actual final cone, ADS or hip");
        check(cone*desperadoConeMultiplier(true,WeaponClass::pistol,rank,false)==cone,"expired effect preserves exact original spread");
    }
    for(auto cls:{WeaponClass::none,WeaponClass::assault,WeaponClass::smg,WeaponClass::dmr,WeaponClass::sniper,WeaponClass::shotgun})
        check(desperadoConeMultiplier(true,cls,3,true)==1,"other weapon classes unchanged");
    check(desperadoConeMultiplier(false,WeaponClass::pistol,3,true)==1,"workbench permanent preview unchanged");
    check(desperadoConeMultiplier(true,WeaponClass::pistol,0,true)==1,"no perk grants no zero-spread");
    check(desperadoConeMultiplier(true,WeaponClass::pistol,4,true)==1,"invalid rank grants no effect");

    DesperadoState owner;CenterNotices notices;double now=0;
    auto render=[&]{return notices.render(now,[&](unsigned id){return NoticeState{id==112&&owner.active(now)};},[](unsigned id,NoticeState,const std::string&){return std::string(procLabels[id]);});};
    // 8 s with the pistol drawn activates; the row stays until the empowered shot.
    check(!owner.observe(42,now),"drawn pistol starts the count");
    now=8;check(owner.observe(42,now),"8 s activates");notices.add(112,persistentProc(112),now);
    check(render()=="데스페라도 적용 중","active-only exact persistent label");
    now=20;check(render()=="데스페라도 적용 중","row persists until the shot (no timeout)");
    const bool boosted=owner.consumeShot(42,now);
    check(boosted&&render().empty(),"the empowered shot consumes gameplay state and row even without a hit callback");
    check(procLabels[2].empty(),"there is no end notification label");
    now=27.9;check(!owner.observe(42,now)&&render().empty(),"no reactivation before 8 s after the shot");
    now=28;check(owner.observe(42,now),"reactivates 8 s after the empowered shot");notices.add(112,true,now);
    now=29;check(!owner.observe(42,now,false)&&render().empty(),"holstering clears the row without an end notice");
    std::cout<<"PASS "<<checks<<" Desperado actual cone, active row and 8 s cycle checks\n";
}
