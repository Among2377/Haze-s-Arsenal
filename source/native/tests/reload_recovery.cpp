#include "../src/ReloadRecovery.h"
#include "../src/Magazine.h"
#include "../src/AkimboPolicy.h"
#include "../src/ShotgunPolicy.h"
#include "../src/InterruptPolicy.h"
#include <array>
#include <cstdio>
#include <cstdlib>
using Watch=ufg::ReloadRecovery;
static int checks=0;
static void check(bool value,const char* label){++checks;if(!value){std::printf("FAILED %s\n",label);std::exit(1);}}
int main(){
    using Result=Watch::Result;
    check(!ufg::interruptsReload({}),"normal actor preserves loading");
    const std::array<ufg::ReloadMotion,8> motions{{
        {true},{false,true},{false,false,true},{false,false,false,true},
        {false,false,false,false,true},{false,false,false,false,false,true},
        {false,false,false,false,false,false,true},{false,false,false,false,false,false,false,true}}};
    for(const auto& motion:motions)check(ufg::interruptsReload(motion),"each real interrupted actor state cancels");
    for(auto tag:{"jumpstandingstart","jumpdirectionalstart","jumpup","jumpfall","jumpfalldirectional","swimstart","ragdoll","idlefurniturestart"})
        check(ufg::reloadMotionEvent(tag),"real motion entry graph event");
    for(auto tag:{"idlestop","tailcombatidle","tailsneakidle","attackstop","reloadstop","jumpland","reload","reloadfast",""})
        check(!ufg::reloadMotionEvent(tag),"idle completion and ordinary exits are not physical interruption");
    check(!ufg::cancelOnReloadPress(false,false,false),"idle key requests reload");
    check(ufg::cancelOnReloadPress(true,false,false),"second key cancels magazine bolt pump shell");
    check(ufg::cancelOnReloadPress(false,true,false),"second key cancels shell exit blend");
    check(ufg::cancelOnReloadPress(false,false,true),"second key cancels between akimbo hands");
    {
        Watch watch;watch.begin(2.666667,2.546667,false);
        check(!watch.graphStopped(.1,false),"old outgoing entry event ignored");
        check(!watch.graphStopped(1.0,true),"stop while dispatch is pending ignored");
        check(watch.evaluate(true,false,1.2,false)==Result::keep,"entry noise never starts an exit countdown");
        check(watch.graphStopped(2.471667,false),"actual early crossbow graph exit observed");
        check(watch.evaluate(true,false,2.55,true)==Result::keep,"normal complete proof survives graph exit before minimum");
        check(watch.evaluate(true,false,2.9,true)==Result::keep,"idle after normal end cannot false cancel proved loading");
        check(watch.evaluate(true,false,3.5,true)==Result::proofTimeout,"faulted completion cannot wait forever even with proof");
    }
    {
        Watch watch;watch.begin(2.666667,2.546667,false);watch.graphStopped(2.471667,false);
        check(watch.evaluate(true,false,2.80,false)==Result::keep,"allow deferred callbacks to settle");
        watch.graphStopped(2.81,false);
        check(watch.evaluate(true,false,2.83,false)==Result::graphExitedWithoutProof,"duplicate stop cannot prolong missing-proof recovery");
        watch.restart();check(watch.evaluate(true,false,2.9,false)==Result::keep,"one legitimate animation retry resets exit evidence");
        check(watch.evaluate(true,false,3.417,false)==Result::proofTimeout,"missing all events cancels after expected length plus grace");
    }
    {
        Watch watch;watch.begin(6.0,5.88,false);
        check(watch.evaluate(true,false,6.7,false)==Result::keep,"long machine-gun authored time respected");
        check(watch.evaluate(true,false,6.76,false)==Result::proofTimeout,"long magazine has a bounded proof deadline");
        check(watch.evaluate(false,false,20,false)==Result::keep,"completed action clears obsolete watch");
        watch.begin(.7,.67,false);watch.graphStopped(.505,false);
        check(watch.evaluate(true,false,.72,true)==Result::keep,"pump proof during normal graph exit grace preserved");
        check(watch.evaluate(true,false,.86,false)==Result::graphExitedWithoutProof,"missing pump proof safely retires state");
    }
    {
        ufg::Magazine bolt;bolt.capacity=5;bolt.loaded=3;bolt.needsCycle=true;
        check(bolt.startCycle(2.28),"owed bolt begins");bolt.cancel();
        check(bolt.loaded==3&&bolt.needsCycle&&bolt.cycleBlocked&&!bolt.reloading,"interrupted bolt keeps rounds and chamber obligation");
        check(ufg::resumeBoltClick(true,true,true,true,false,bolt.needsCycle,bolt.cycleBlocked),"fresh trigger still resumes interrupted bolt");
        const hazeShotgun::Context context{1,0x101b,hazeShotgun::View::ThirdPerson,true};
        hazeShotgun::PumpState pump;pump.restore(hazeShotgun::ActionType::Pump,true,context);
        auto token=pump.begin(context);check(token.generation!=0,"owed pump begins");pump.cancel();
        check(pump.required()&&!pump.active()&&!pump.canFire(context),"interrupted pump retains obligation");
    }
    {
        ufg::Magazine mag;mag.capacity=7;mag.loaded=2;
        check(mag.startReload(50,2.546667),"magazine begins with existing rounds");
        Watch watch;watch.begin(2.666667,mag.minimum,false);watch.graphStopped(1.0,false);
        check(watch.evaluate(true,false,1.36,false)==Result::graphExitedWithoutProof,"interposed motion ends missing-proof magazine");
        mag.cancel();check(mag.loaded==2&&!mag.reloading&&!mag.fault,"safe cancel never fills or faults the magazine");
        check(mag.startReload(50,2.546667),"new reload allowed after cancellation");
        check(!mag.complete(50),"time-only watchdog does not manufacture proof");
    }
    {
        const hazeShotgun::Context context{2,0x101b,hazeShotgun::View::ThirdPerson,true};
        hazeShotgun::ReloadState shells;int loaded=1;
        check(shells.start(context,hazeShotgun::ReloadType::ShellByShell,loaded,7,50),"shell action begins");
        auto shell=shells.beginInsertion(context,loaded,7,50);
        check(shells.insert(shell,context,loaded,7,50)&&loaded==2,"one proved shell is committed");
        Watch watch;watch.begin(.6,0,true);
        check(watch.deadline()==8.0&&watch.evaluate(true,false,6.0,false)==Result::keep,"continuous seven-insertion clip is not mistaken for table single-insert duration");
        watch.graphStopped(6.0,false);check(watch.evaluate(true,false,6.36,false)==Result::graphExitedWithoutProof,"interrupted continuous action cancels promptly on real exit");
        shells.cancel();check(loaded==2&&!shells.active(),"already inserted shell survives cancel");
        check(!shells.insert(shell,context,loaded,7,50)&&loaded==2,"late shell cannot insert after cancel");
    }
    {
        std::array<ufg::Magazine,2> bank;for(auto& m:bank)m.capacity=7;
        bank[0].loaded=7;check(bank[1].startReload(13,2.546667),"left starts after right was proved");
        bank[1].cancel();check(bank[0].loaded==7&&bank[1].loaded==0,"completed right magazine survives cancelled left chain");
        const hazeAkimbo::ReloadContext owner{8,10,3,0x1031,42,9,false};
        hazeAkimbo::ReloadProof proof;proof.begin(owner,hazeAkimbo::Hand::left);
        check(proof.record(hazeAkimbo::ReloadEvent::attach,owner,true,false,true),"G09 attachment proof remains unchanged");
        check(!proof.record(hazeAkimbo::ReloadEvent::doneRight,owner,true,false,true),"wrong hand cannot finish interrupted left");
        check(!proof.record(hazeAkimbo::ReloadEvent::engineStop,owner,true,false,true),"generic graph stop still grants no G09 completion");
        check(proof.record(hazeAkimbo::ReloadEvent::doneLeft,owner,true,false,true),"real matching G09 done accepted");
        Watch watch;watch.begin(2.666667,2.546667,false);watch.graphStopped(2.471667,false);
        check(watch.evaluate(true,false,2.55,proof.attached&&proof.done)==Result::keep,"proved G09 left completes through normal early graph exit");
        proof.clear();check(!proof.record(hazeAkimbo::ReloadEvent::doneLeft,owner,true,false,true),"cancelled G09 proof cannot replay");
    }
    std::printf("reload recovery: %d checks passed\n",checks);
}
