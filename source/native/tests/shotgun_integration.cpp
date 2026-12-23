#include "../src/Magazine.h"
#include "../src/ShotgunCatalog.h"
#include "../src/ShotgunEventPolicy.h"
#include "../src/ReloadPolicy.h"
#include "../src/AmmoRacePolicy.h"
#include "../src/ShotAccounting.h"
#include "../src/ShotgunLaunchPolicy.h"
#include "../../marksmanship/src/ShotgunPelletPerks.h"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>

namespace {
unsigned checks=0;
void require(bool ok,const char* expression,int line) {
    ++checks;
    if(!ok){std::cerr<<"FAILED line "<<line<<": "<<expression<<'\n';std::exit(1);}
}
#define REQUIRE(x) require(bool(x),#x,__LINE__)
using namespace hazeShotgun;
Context first{31,0x0300101b,View::FirstPerson,true};
bool near(double a,double b){return std::abs(a-b)<1e-6;}

void pelletPerkPreparation(){
    using namespace haze::marksmanship;
    REQUIRE(shotgunPelletPerks.size()==1);
    for(unsigned r=0;r<=3;++r)REQUIRE(shotgunPelletBonus(shotgunPelletPerks,[r](unsigned id){return id==188?r:0u;})==r);
    const std::array<ShotgunPelletPerkRule,2> sample{{{1,{2,3,4,5,6}},{2,{1,2,3,4,5}}}};
    REQUIRE(shotgunPelletBonus(sample,[](unsigned){return 0u;})==0);
    REQUIRE(shotgunPelletBonus(sample,[](unsigned id){return id==1?2u:0u;})==3);
    REQUIRE(shotgunPelletBonus(sample,[](unsigned){return 2u;})==5);
    REQUIRE(shotgunPelletBonus(sample,[](unsigned){return 6u;})==0);
    const std::array<ShotgunPelletPerkRule,2> oversized{{{1,{~0u}},{2,{~0u}}}};
    REQUIRE(shotgunPelletBonus(oversized,[](unsigned){return 1u;})==63);
    REQUIRE(effectivePellets({0},2)==0&&effectivePellets({65},2)==0);
    for(unsigned base=1;base<=64;++base)for(unsigned bonus:{0u,1u,4u,63u,~0u}){
        const unsigned count=effectivePellets({static_cast<std::uint16_t>(base)},bonus);
        REQUIRE(count>=base&&count<=64);
        ufg::ShotReceipt receipt;receipt.begin(9,0x0300101b,0x0300280a,count);
        REQUIRE(launchPellets({static_cast<std::uint16_t>(base)},true,receipt,receipt.weapon,receipt.ammo)==count);
        REQUIRE(launchPellets({static_cast<std::uint16_t>(base)},false,receipt,receipt.weapon,receipt.ammo)==base);
        REQUIRE(!launchPellets({static_cast<std::uint16_t>(base)},true,receipt,receipt.weapon+1,receipt.ammo));
        // All extra pellets remain one shell: one XP claim / one inventory use.
        ufg::ShotXP xp;unsigned awards=0;
        for(unsigned n=0;n<count;++n){receipt.observe(receipt.weapon,receipt.ammo);if(xp.claim())++awards;}
        REQUIRE(receipt.confirmed(9)&&awards==1);
        REQUIRE(!launchPellets({static_cast<std::uint16_t>(base)},true,receipt,receipt.weapon,receipt.ammo));
        REQUIRE(ufg::repairMissingConsumption(true,true,receipt.confirmed(9),0,0,5));
        REQUIRE(!ufg::repairMissingConsumption(true,true,receipt.confirmed(9),1,0,4));
        if(count>1){
            receipt.begin(10,receipt.weapon,receipt.ammo,count);
            for(unsigned n=1;n<count;++n)receipt.observe(receipt.weapon,receipt.ammo);
            REQUIRE(receipt.partial(10)&&!receipt.confirmed(10));
            REQUIRE(!ufg::repairMissingConsumption(true,true,receipt.confirmed(10),0,0,5));
        }
    }
    // Perk reset after authorization affects the next shell, not this receipt.
    ufg::ShotReceipt snapshot;snapshot.begin(1,42,43,effectivePellets({8},4));
    REQUIRE(effectivePellets({8},0)==8&&launchPellets({8},true,snapshot,42,43)==12);
    snapshot.begin(1,42,43,65);REQUIRE(!launchPellets({8},true,snapshot,42,43));
    snapshot.begin(1,42,43,7);REQUIRE(!launchPellets({8},true,snapshot,42,43));
}

// Exercise production policies together. This is deliberately engine-free:
// graph dispatch, blending and real inventory transactions need game testing.
void eventRouting() {
    for(auto view:{View::FirstPerson,View::ThirdPerson}){
        const auto suffix=view==View::FirstPerson?"fp":"tp";
        const auto other=view==View::FirstPerson?View::ThirdPerson:View::FirstPerson;
        for(unsigned step=1;step<=7;++step){
            for(auto stem:{"hazeshellinsert_","hazeshellend_"}){
                auto e=parseEvent(std::string(stem)+suffix+"_"+std::to_string(step));
                REQUIRE(e&&e->view==view&&e->cycle==step);
                auto at=eventTime(*e);
                REQUIRE(currentEvent(*e,view,false,false,step,at));
                REQUIRE(!currentEvent(*e,other,false,false,step,at));
                REQUIRE(!currentEvent(*e,view,false,false,step,at-.041));
                REQUIRE(!currentEvent(*e,view,true,false,step,at));
                REQUIRE(!currentEvent(*e,view,false,true,step,at));
                REQUIRE(!currentEvent(*e,view,false,false,step==7?1:step+1,at));
                REQUIRE(!currentEvent(*e,view,false,false,step,std::numeric_limits<double>::quiet_NaN()));
            }
        }
        auto start=parseEvent(std::string("hazeshellstartend_")+suffix);
        auto pump=parseEvent(std::string("hazepumpdone_")+suffix);
        REQUIRE(start&&pump);
        REQUIRE(currentEvent(*start,view,true,false,0,eventTime(*start)));
        REQUIRE(!currentEvent(*start,view,false,false,1,eventTime(*start)));
        REQUIRE(currentEvent(*pump,view,false,true,0,eventTime(*pump)));
        REQUIRE(!currentEvent(*pump,view,true,true,0,eventTime(*pump)));
        REQUIRE(!currentEvent(*pump,view,false,true,0,eventTime(*pump)-.041));
    }
    for(auto bad:{"hazeshellinsert", "hazeshellinsert_fp_0", "hazeshellinsert_fp_8", "hazeshellend_tp_1x", "hazepumpdone_fp_1", "hazeshellstartend_xp", "hazeshellend_fp_4294967296"})
        REQUIRE(!parseEvent(bad));
}

void partialEmptyReloadCancel() {
    for(int inserted:{0,1,3}){
        ufg::Magazine magazine;magazine.capacity=7;magazine.loaded=0;
        ReloadState reload;PumpState pump;
        REQUIRE(reload.start(first,ReloadType::ShellByShell,magazine.loaded,magazine.capacity,20));
        // Opening an empty gun creates an obligation independent of how many
        // loop commits survive cancellation. Native stores this in needsCycle.
        magazine.needsCycle=true;pump.restore(ActionType::Pump,true,first);
        for(int i=0;i<inserted;++i){
            auto token=reload.beginInsertion(first,magazine.loaded,magazine.capacity,20);
            REQUIRE(reload.insert(token,first,magazine.loaded,magazine.capacity,20));
            REQUIRE(!reload.insert(token,first,magazine.loaded,magazine.capacity,20));
            REQUIRE(reload.finishInsertion(token,first));
        }
        reload.cancel();pump.cancel();magazine.cancel();
        REQUIRE(magazine.loaded==inserted&&magazine.needsCycle&&magazine.cycleBlocked);
        REQUIRE(!fireAllowed(first,reload,pump));
        REQUIRE(magazine.request(20,.75)==0);
        auto cycle=pump.begin(first);REQUIRE(cycle.generation&&pump.complete(cycle,first));
        magazine.needsCycle=magazine.cycleBlocked=false;
        REQUIRE(fireAllowed(first,reload,pump));
        REQUIRE((magazine.request(20,.75)!=0)==(inserted>0));
    }
}

void sevenShellsAndStaleCallbacks() {
    for(auto view:{View::FirstPerson,View::ThirdPerson}){
        auto ctx=first;ctx.view=view;
        ReloadState reload;PumpState pump;ufg::Magazine mag;mag.capacity=7;
        REQUIRE(reload.start(ctx,rem870.reload,0,7,20));
        pump.restore(rem870.action,true,ctx);mag.needsCycle=true;
        ShellToken prior{};
        for(unsigned step=1;step<=7;++step){
            auto shell=reload.beginInsertion(ctx,mag.loaded,mag.capacity,20);
            REQUIRE(shell.cycle==step&&shell.reload.generation!=0);
            const std::string suffix=view==View::FirstPerson?"fp":"tp";
            auto insert=parseEvent("hazeshellinsert_"+suffix+"_"+std::to_string(step));
            auto end=parseEvent("hazeshellend_"+suffix+"_"+std::to_string(step));
            REQUIRE(insert&&end);
            REQUIRE(!reload.finishInsertion(shell,ctx)); // completion before insertion
            REQUIRE(!reload.insert(prior,ctx,mag.loaded,mag.capacity,20));
            REQUIRE(currentEvent(*insert,view,false,false,shell.cycle,eventTime(*insert)));
            REQUIRE(reload.insert(shell,ctx,mag.loaded,mag.capacity,20));
            REQUIRE(!reload.insert(shell,ctx,mag.loaded,mag.capacity,20));
            REQUIRE(mag.loaded==static_cast<int>(step));
            REQUIRE(currentEvent(*end,view,false,false,shell.cycle,eventTime(*end)));
            REQUIRE(reload.finishInsertion(shell,ctx));
            REQUIRE(!reload.finishInsertion(shell,ctx));
            prior=shell;
        }
        REQUIRE(!reload.beginInsertion(ctx,mag.loaded,mag.capacity,20).cycle);
        REQUIRE(reload.finish(reload.token(),ctx));
        REQUIRE(!fireAllowed(ctx,reload,pump)); // full tube still needs closing
        auto oldPump=pump.begin(ctx);REQUIRE(oldPump.generation);
        pump.cancel();auto freshPump=pump.begin(ctx);
        REQUIRE(freshPump.generation!=oldPump.generation);
        REQUIRE(!pump.complete(oldPump,ctx));REQUIRE(pump.complete(freshPump,ctx));
        REQUIRE(fireAllowed(ctx,reload,pump)&&mag.loaded==7);
        auto changed=ctx;++changed.session;
        REQUIRE(reload.start(changed,rem870.reload,6,7,20));
        int loaded=6;auto fresh=reload.beginInsertion(changed,loaded,7,20);
        REQUIRE(!reload.insert(prior,changed,loaded,7,20));
        REQUIRE(reload.insert(fresh,changed,loaded,7,20)&&loaded==7);
    }
}

void lastShotSaveAndAmmoSwap() {
    ufg::Magazine mag;mag.capacity=7;mag.loaded=1;
    ReloadState reload;PumpState pump;
    auto shot=mag.request(10,.75);REQUIRE(shot&&mag.authorize(shot));
    REQUIRE(mag.finish(shot,1)&&mag.loaded==0);
    REQUIRE(pump.committedShot(ActionType::Pump,first));mag.needsCycle=true;
    const auto savedLoaded=mag.loaded;const bool savedNeeds=mag.needsCycle;
    auto afterLoad=first;++afterLoad.session;
    mag.restore(savedLoaded,mag.sequence,mag.shots,false);
    // Pump serialization intentionally restores required even at loaded==0;
    // Magazine::restore's bolt-specific loaded>0 shortcut must not be reused.
    mag.needsCycle=savedNeeds;pump.restore(ActionType::Pump,savedNeeds,afterLoad);
    REQUIRE(mag.loaded==0&&pump.required()&&!fireAllowed(afterLoad,reload,pump));
    auto old=pump.begin(afterLoad);REQUIRE(old.generation);
    // Ammo material changes invalidate the current clip and loaded count;
    // they preserve the independent action requirement, never grant shells.
    reload.cancel();pump.cancel();mag.cancel();mag.loaded=0;
    mag.needsCycle=pump.required();
    REQUIRE(mag.needsCycle&&mag.loaded==0&&!pump.complete(old,afterLoad));
    auto current=pump.begin(afterLoad);REQUIRE(current.generation&&pump.complete(current,afterLoad));
    mag.needsCycle=false;REQUIRE(mag.request(10,.75)==0); // empty remains empty
    auto other=afterLoad;other.view=View::ThirdPerson;
    REQUIRE(reload.start(afterLoad,rem870.reload,0,7,10));
    auto insert=reload.beginInsertion(afterLoad,mag.loaded,7,10);
    reload.invalidate(other);
    REQUIRE(!reload.insert(insert,other,mag.loaded,7,10)&&mag.loaded==0);
}

void magazineTimeline() {
    for(bool firstPerson:{false,true}){
        auto timing=reloadTiming(26,firstPerson,false);
        REQUIRE(near(timing.attach,.533333));
        REQUIRE(near(timing.length,2.5));
        for(double dt:{1./240,1./60,1./24,.25}){
            ufg::Magazine mag;mag.capacity=20;mag.loaded=0;
            REQUIRE(mag.startReload(30,timing.length-.12));
            const double stop=timing.length-.03;
            while(mag.elapsed<stop){
                mag.advance(dt);
                if(mag.elapsed>=timing.attach)mag.attached=true;
                REQUIRE(!mag.complete(30)); // no genuine completion event yet
            }
            mag.ended=true;
            REQUIRE(mag.complete(30)&&mag.loaded==20&&!mag.needsCycle);
            REQUIRE(!mag.complete(30));
        }
    }
}

void eventBeforeUpdateAtLowFPS() {
    // Animation emission can precede native timer advance in the same frame.
    // Identity remains valid even while a preceding-frame clock is too early;
    // the event is retained and its action waits for the production time gate.
    for(auto view:{View::FirstPerson,View::ThirdPerson})for(double frame:{.05,.125,.25}){
        auto ctx=first;ctx.view=view;
        const std::string suffix=view==View::FirstPerson?"fp":"tp";
        auto insert=parseEvent("hazeshellinsert_"+suffix+"_1");
        auto end=parseEvent("hazeshellend_"+suffix+"_1");
        auto done=parseEvent("hazepumpdone_"+suffix);
        REQUIRE(insert&&end&&done);
        ReloadState reload;PumpState pump;ufg::Magazine mag;mag.capacity=7;
        REQUIRE(reload.start(ctx,rem870.reload,mag.loaded,7,20));
        auto shell=reload.beginInsertion(ctx,mag.loaded,7,20);
        pump.restore(ActionType::Pump,true,ctx);mag.needsCycle=true;
        mag.reloading=true;mag.minimum=.47;
        mag.elapsed=eventTime(*insert)-frame;
        REQUIRE(!currentEvent(*insert,view,false,false,1,mag.elapsed));
        const bool pendingInsert=matchesPhase(*insert,view,false,false,1);
        REQUIRE(pendingInsert&&mag.loaded==0);
        mag.advance(frame);
        REQUIRE(currentEvent(*insert,view,false,false,1,mag.elapsed));
        REQUIRE(reload.insert(shell,ctx,mag.loaded,7,20)&&mag.loaded==1);
        mag.elapsed=eventTime(*end)-frame;
        REQUIRE(!currentEvent(*end,view,false,false,1,mag.elapsed));
        const bool pendingEnd=matchesPhase(*end,view,false,false,1);
        REQUIRE(pendingEnd&&mag.elapsed<mag.minimum);
        mag.advance(frame);
        REQUIRE(mag.elapsed>=mag.minimum&&reload.finishInsertion(shell,ctx));
        reload.cancel();
        auto pumpToken=pump.begin(ctx);REQUIRE(pumpToken.generation);
        mag.cycling=true;mag.minimum=.67;mag.elapsed=eventTime(*done)-frame;
        REQUIRE(!currentEvent(*done,view,false,true,0,mag.elapsed));
        const bool pendingPump=matchesPhase(*done,view,false,true,0);
        REQUIRE(pendingPump&&pump.required()&&mag.elapsed<mag.minimum);
        mag.advance(frame);
        REQUIRE(mag.elapsed>=mag.minimum&&pump.complete(pumpToken,ctx));
        REQUIRE(!pump.complete(pumpToken,ctx));
        // Cancellation between receipt and the deferred clock advance cannot
        // make an old insertion event valid in a fresh session.
        REQUIRE(reload.start(ctx,rem870.reload,mag.loaded,7,20));
        auto late=reload.beginInsertion(ctx,mag.loaded,7,20);
        reload.cancel();++ctx.session;
        REQUIRE(reload.start(ctx,rem870.reload,mag.loaded,7,20));
        REQUIRE(!reload.insert(late,ctx,mag.loaded,7,20)&&mag.loaded==1);
    }
}

void shellAccountingAndOldTables() {
    ufg::ShotReceipt proof;proof.begin(7,0x101a,0x280a,8);
    for(unsigned pellet=1;pellet<=8;++pellet){
        proof.observe(0x101a,0x280a);
        REQUIRE(proof.confirmed(7)==(pellet==8));
        REQUIRE(proof.partial(7)==(pellet<8));
    }
    REQUIRE(ufg::repairMissingConsumption(true,true,proof.confirmed(7),0,0,500));
    REQUIRE(!ufg::repairMissingConsumption(true,true,proof.confirmed(7),1,0,499));
    ufg::ShotXP xp;REQUIRE(!xp.claim(false));REQUIRE(xp.claim());
    for(unsigned target=0;target<3;++target)for(unsigned pellet=0;pellet<8;++pellet)REQUIRE(!xp.claim());
    auto old=ufg::parseAmmoRaceRow("Skyrim.esm|08883C|.9|1|.8|1|.9|1.1|.9|1.2|.95|1.2");
    auto now=ufg::parseAmmoRaceRow("Skyrim.esm|08883C|.9|1|.8|1|.9|1.1|.9|1.2|.95|1.2|0|1.3");
    REQUIRE(old&&now);
    for(unsigned c=0;c<5;++c)for(bool silver:{false,true})REQUIRE(old->rates.get(c,silver)==now->rates.get(c,silver));
    REQUIRE(!old->rates.get(5,false)&&!old->rates.get(5,true));
    REQUIRE(ufg::ammoRaceRate(&old->rates,5,false,.75f)==.75f);
    REQUIRE(ufg::ammoRaceRate(&now->rates,5,false,.75f)==0.f);
    REQUIRE(ufg::ammoRaceRate(&now->rates,5,true,.75f)==1.3f);
    REQUIRE(!ufg::parseAmmoRaceRow("Skyrim.esm|08883C|1|1|1|1|1|1|1|1|1|1|1"));
    REQUIRE(!ufg::parseAmmoRaceRow("Skyrim.esm|08883C|1|1|1|1|1|1|1|1|1|1|1|1|1"));
}
void nativeGraphCannotBypassShell() {
    ufg::Magazine mag;mag.capacity=7;mag.loaded=2;
    ReloadState reload;PumpState pump;
    ufg::ShotReceipt receipt;
    constexpr unsigned weapon=0x0300101b,ammo=0x0300280a;
    auto gate=[&](unsigned w=0x0300101b,unsigned a=0x0300280a){return playerLaunchAllowed(
        true,true,mag.pending,mag.authorized,weapon,ammo,w,a,receipt);};
    REQUIRE(!gate()); // Physical/native graph release is not a shell receipt.
    auto token=mag.request(20,.75);REQUIRE(token&&!gate());
    REQUIRE(mag.authorize(token));receipt.begin(token,weapon,ammo,8);
    REQUIRE(gate());REQUIRE(!gate(weapon+1));REQUIRE(!gate(weapon,ammo+1));
    receipt.observe(weapon,ammo);REQUIRE(!gate()); // No second expansion while Fire is active.
    for(unsigned i=1;i<8;++i)receipt.observe(weapon,ammo);
    REQUIRE(mag.finish(token,1));REQUIRE(!gate());
    REQUIRE(pump.committedShot(ActionType::Pump,first));mag.needsCycle=true;
    REQUIRE(!mag.request(20,.75)&&!gate());
    auto cycle=pump.begin(first);REQUIRE(cycle.generation);
    REQUIRE(!gate()); // Cycling HUD cannot be accompanied by a vanilla launch.
    REQUIRE(pump.complete(cycle,first));mag.needsCycle=false;mag.cooldown=0;
    token=mag.request(19,.75);REQUIRE(token&&mag.authorize(token));
    receipt.begin(token,weapon,ammo,8);REQUIRE(gate());
    auto stale=receipt;stale.token-=1;
    REQUIRE(!playerLaunchAllowed(true,true,token,true,weapon,ammo,weapon,ammo,stale));
    REQUIRE(!playerLaunchAllowed(false,true,token,true,weapon,ammo,weapon,ammo,receipt));
    REQUIRE(!playerLaunchAllowed(true,false,token,true,weapon,ammo,weapon,ammo,receipt));
    PlayerLaunchLease lease;
    REQUIRE(!lease.claim(31,weapon,token,false));
    REQUIRE(lease.claim(31,weapon,token,true));
    REQUIRE(!lease.claim(31,weapon,token,true)); // Failed originalLaunch cannot be replayed.
    REQUIRE(lease.claim(31,weapon+1,token,true)); // Another gun's equal sequence is independent.
    REQUIRE(lease.claim(32,weapon,token,true)); // Save/load changes session ownership.
}
}
// Additional integration coverage shares the production policies above.
#include "shotgun_feed_tests.h"
int main(){
    // Catalog wiring: automatic and shell insertion are independent; only the
    // Winchester requires a pump after an accepted shot.
    for(unsigned id:{0x101Cu,0x101Du,0x101Eu}){
        const auto spec=specification(id);REQUIRE(spec&&shellLoading(spec));
        REQUIRE(automaticAction(spec)==(id!=0x101E));
        Context c{47,id,View::FirstPerson,true};PumpState pump;
        pump.restore(spec->action,false,c);REQUIRE(pump.committedShot(spec->action,c));
        REQUIRE(pump.required()==(id==0x101E));
    }
    pumpToFeedTransition();
    pelletPerkPreparation();
    feedExitAndInterrupt();
    continuousFeedCombinations();
    eventRouting();partialEmptyReloadCancel();sevenShellsAndStaleCallbacks();
    lastShotSaveAndAmmoSwap();magazineTimeline();eventBeforeUpdateAtLowFPS();shellAccountingAndOldTables();nativeGraphCannotBypassShell();
    std::cout<<"Shotgun policy integration: "<<checks<<" checks passed (engine-free)\n";
}
