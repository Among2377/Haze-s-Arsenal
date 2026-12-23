#include "../../marksmanship/src/PowerAudioPolicy.h"
#include "../../marksmanship/src/NoticePolicy.h"
#include "../../marksmanship/src/ProcNotices.h"
#include <cstdlib>
#include <iostream>
#include <limits>
using namespace haze::marksmanship;
int checks=0;
void check(bool ok,const char* why){++checks;if(!ok){std::cerr<<"FAIL: "<<why<<'\n';std::exit(1);}}
int main(){
    ConsecutiveHits<6> hitRun;ConsecutiveHits<10> fireNet;RefreshingStacks stacks;   // the unused HitRunCounter alias was removed
    unsigned procs=0,tenths=0;
    for(int i=1;i<=42;++i){
        const double t=i*.05;
        const bool sixth=hitRun.hit(t),tenth=fireNet.hit(t);
        check(sixth==(i%6==0),"Hit and Run triggers at 6,12,18... eligible hits");
        if(sixth){++procs;stacks.add(t,6,5);}
        if(tenth)++tenths;
        check(stacks.count(t)==std::min(unsigned(i/6),5u),"every six hits adds one stack, capped at five");
    }
    check(procs==7&&tenths==4,"6-hit and 10-hit perks stay independent");
    check(stacks.count(8.099)==5&&stacks.count(8.101)==0,"at-cap proc refreshes all six-second stacks");
    hitRun.clear();
    for(int i=0;i<5;++i)check(!hitRun.hit(10+i*.1),"first five hits do not proc");
    check(!hitRun.hit(12),"one-second gap resets partial counter");
    for(int i=1;i<=5;++i)check(hitRun.hit(12+i*.1)==(i==5),"six fresh hits required after gap");
    hitRun.clear();
    for(int i=0;i<5;++i)hitRun.hit(20+i*.1);
    hitRun.clear();
    for(int i=0;i<6;++i)check(hitRun.hit(20.5+i*.05)==(i==5),"weapon/combat reset drops partial progress");
    hitRun.clear();
    for(int i=0;i<5;++i)hitRun.hit(30+i*.1);
    hitRun.hit(std::numeric_limits<double>::quiet_NaN());
    for(int i=0;i<6;++i)check(hitRun.hit(31+i*.05)==(i==5),"invalid clock clears partial sequence");
    check(procNoticeText("히트 앤 런",7,5,5)=="히트 앤 런 (5/5중첩)","stack text uses current stacks, not seven queued procs");
    check(procNoticeText("런 앤 건",2,1,2)=="런 앤 건 (1/2중첩)","independent expired stacks are reflected at display time");
    check(procNoticeText("히트 앤 런",4,0,5).empty(),"expired stacks never appear as active");
    check(procNoticeText("처치",3)=="처치 (3회)","other notices retain batched event count");
    constexpr bool center[]{true,true,false,false},engine[]{true,false,true,false};
    for(int mode=0;mode<4;++mode){auto c=noticeChannels(mode);check(c.center==center[mode]&&c.engine==engine[mode],"four notification destinations");}
    check(validNoticeMode(-1)==0&&validNoticeMode(9)==0,"invalid saved mode falls back to both");

    PowerController powers;
    const PowerContext ar{10,WeaponClass::assault,true,false,false,false,100,30};
    const PowerContext dmr{20,WeaponClass::dmr,true,false,false,false,100,10};
    const PowerContext sniper{30,WeaponClass::sniper,true,false,false,false,100,5};
    float mana=1000;int loaded=0;
    check(powers.activate(Power::overheat,2,ar,10,mana,loaded)==PowerFailure::none,"normal ability activates");
    check(mana==850&&loaded==30&&powers.cooldown(Power::overheat,10)==55,"normal resources and cooldown");
    powers.setZeroCooldowns(true);
    check(powers.zeroCooldownsEnabled()&&powers.cooldown(Power::overheat,10)==0&&powers.active(10),"test toggle clears cooldown, preserving active ability");
    check(powers.activate(Power::overheat,2,ar,10,mana,loaded)==PowerFailure::alreadyActive,"zero cooldown never permits overlapping powers");
    powers.end();
    for(auto [power,context]:{std::pair{Power::overheat,ar},std::pair{Power::curtainCall,dmr},std::pair{Power::deadEye,sniper}}){
        mana=1000;loaded=0;
        check(powers.activate(power,1,context,20,mana,loaded)==PowerFailure::none,"all three abilities support zero cooldown test");
        check(powers.cooldown(power,20)==0&&mana==850,"only cooldown bypassed, mana still consumed");
        const auto before=powers.remainingShots();powers.resetCooldowns();
        check(powers.active(20)&&powers.remainingShots()==before,"one-shot reset leaves active effect and rounds intact");
        powers.end();mana=0;
        check(powers.activate(power,1,context,21,mana,loaded)==PowerFailure::magicka,"test still requires magicka");
        mana=1000;auto empty=context;empty.inventoryAmmo=0;
        check(powers.activate(power,1,empty,21,mana,loaded)==PowerFailure::ammunition,"test still requires ammunition");
        check(mana==1000,"failure consumes no magicka");
    }
    powers.setZeroCooldowns(false);mana=1000;
    powers.activate(Power::curtainCall,1,dmr,30,mana,loaded);
    check(powers.cooldown(Power::curtainCall,30)==60,"turning test off restores future normal cooldown");
    auto saved=powers.remainingCooldowns(30);powers.end();powers.setZeroCooldowns(true);
    powers.restoreCooldowns(saved,100);
    check(!powers.zeroCooldownsEnabled()&&powers.cooldown(Power::curtainCall,100)==60,"load disables test and restores recorded cooldown");
    powers.setZeroCooldowns(true);powers=PowerController{};
    check(!powers.zeroCooldownsEnabled(),"new game/revert defaults to normal cooldowns");

    PowerAudioState audio;
    mana=1000;powers.activate(Power::curtainCall,2,dmr,0,mana,loaded);
    int soundCount=0;
    for(int i=0;i<4;++i){
        auto preview=powers.previewShot(dmr.weapon,.1+i*.1);
        check(enhancedShotSound(preview)==(i==3),"only finale replaces normal gun sound");
        const auto before=powers.remainingShots();powers.previewShot(dmr.weapon,.1+i*.1);
        check(powers.remainingShots()==before,"failed/unconfirmed fire preview consumes no round or cue");
        check(!enhancedShotSound(powers.previewShot(999,.1+i*.1)),"other weapon cannot borrow replacement");
        auto shot=powers.confirmedShot(dmr.weapon,.1+i*.1);
        if(enhancedShotEnd(shot.end)){auto action=audio.event(DeadEyeAudioEvent::fired,.1+i*.1);check(action.play==PowerCue::deadEyeShot,"finale uses exact Dead Eye shot sound slot");++soundCount;}
    }
    check(soundCount==1&&!enhancedShotEnd(powers.confirmedShot(dmr.weapon,1).end),"four-shot curtain emits one enhanced cue, no duplicate completion");
    check(powers.cooldown(Power::curtainCall,0)==60,"sound change leaves normal cooldown intact");
    powers.resetCooldowns();mana=1000;powers.activate(Power::curtainCall,1,dmr,2,mana,loaded);
    check(!enhancedShotEnd(powers.update(8,dmr.weapon,true,false)),"curtain timeout never fires finale sound");
    powers.resetCooldowns();mana=1000;powers.activate(Power::curtainCall,1,dmr,10,mana,loaded);
    check(!enhancedShotEnd(powers.end()),"curtain cancellation never fires finale sound");
    mana=1000;powers.activate(Power::deadEye,1,sniper,11,mana,loaded);
    check(enhancedShotSound(powers.previewShot(sniper.weapon,11.5)),"Dead Eye keeps its own enhanced shot sound");
    check(enhancedShotEnd(powers.confirmedShot(sniper.weapon,12).end),"confirmed Dead Eye still produces cue");
    check(!replaceShotSound(false,true,12,{12,13,14}),"NPC gun sounds remain unaffected");
    check(!replaceShotSound(true,false,12,{12,13,14}),"unarmed replacement leaves ordinary gun sounds alone");
    check(replaceShotSound(true,true,12,{12,13,14})&&!replaceShotSound(true,true,15,{12,13,14}),"only the scoped weapon sounds are suppressed");
    std::cout<<"PASS: "<<checks<<" feedback/balance/audio/cooldown checks\n";
}
