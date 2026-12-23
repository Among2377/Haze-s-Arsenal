#include "../src/GunInputPolicy.h"
#include "../src/FirePolicy.h"
#include "../src/HardwareInputPolicy.h"
#include "../src/KeyPolicy.h"
#include "../src/AdsPolicy.h"
#include "../src/SettingsPolicy.h"
#include <vector>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <unordered_set>
int checks=0;
void check(bool value,const char* text){++checks;if(!value){std::cerr<<"FAIL: "<<text<<'\n';std::exit(1);}}
int main(){
 using namespace ufg;
 // Snapshot reconciliation never manufactures an edge or revives an old one.
 for(unsigned device=0;device<4;++device)for(unsigned code:{1u,9u,10u,256u,4096u,32768u}){
  GunInputContext c;c.observe(99,3);PhysicalPrimary h;
  const auto k=(std::uint64_t(device)<<32)|code;
  h.input(k,true,false,c);
  for(unsigned frame=0;frame<36000;++frame){
   auto pressed=hazeHardware::gamepadState(code,code,1.f,1.f);
   if(pressed.known)check(!h.reconcile(true,!pressed.release()),"unbounded legitimate held input is never time-limited");
  }
  check(h.reconcile(true,!hazeHardware::Snapshot{}.release()),"unknown/disconnected/focus-lost snapshot retires old hold");
  check(!h.holding(c),"unknown device cannot remain pressed");
  check(!h.reconcile(true,true),"poll reconnect cannot create press");
  h.input(k,true,false,c);check(h.holding(c),"fresh down re-arms after device recovery");
  check(h.reconcile(true,false),"lost Up reconciles as released");
 }
 for(unsigned macro=0;macro<300;++macro)check(bindableKey(macro)==(keyboardKey(macro)||(macro>=266&&macro<=281)),"MCM key space preserves keyboard and adds standard gamepad range only");
 for(unsigned code:{9u,10u}){
  check(!hazeHardware::gamepadState(code,0,0.f,0.f).pressed,"released analog trigger");
  check(hazeHardware::gamepadState(code,0,1.f,1.f).pressed,"held analog trigger");
  check(hazeHardware::gamepadState(code,0,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::quiet_NaN()).release(),"nonfinite trigger is unknown, never a press");
 }
 check(hazeHardware::family(0)==hazeHardware::family(1)&&hazeHardware::family(2)!=hazeHardware::family(1),"keyboard/mouse are one family and gamepad switch is distinct");
 {const hazeHardware::Owner press{0x1000,0,3};
  check(press==hazeHardware::Owner{0x1000,0,3},"same adapter and player retains a long hold");
  check(!(press==hazeHardware::Owner{0x2000,0,3}),"another delegate cannot inherit the old press");
  check(!(press==hazeHardware::Owner{0x1000,1,3}),"another gamepad user cannot inherit the old press");
  check(!(press==hazeHardware::Owner{0x1000,0,4}),"changed delegate type cannot inherit the old press");
  check(!(press==hazeHardware::Owner{0x1000,0,259}),"changed control-map pad type cannot inherit the old press");
 }
 for(auto mode:{hazeADS::Mode::hold,hazeADS::Mode::toggle}){
  hazeADS::State ads;ads.edge(true,mode,true,99);
  const auto sample=hazeHardware::Snapshot{};
  if(sample.release())ads.edge(false,mode,false,0);
  check(ads.active==(mode==hazeADS::Mode::toggle),"lost Up exits hold ADS but preserves intentional toggle ADS");
  std::unordered_set<std::uint64_t> gestures{0x200000009};
  ads.edge(true,mode,true,99);ads.cancel(); // native invalidation preserves down.
  hazeHardware::resetGestures(ads,gestures);
  check(!ads.down&&gestures.empty(),"family transition discards all old physical ADS leases");
  ads.edge(true,mode,true,99);
  check(ads.active&&ads.down,"mouse RMB fresh down is accepted even if old gamepad LT never delivered Up");
 }
 {bool bashHeld=true;const hazeHardware::Owner oldPad{0x1000,0,3};
  hazeHardware::Snapshot freshPad{true,true,{0x2000,0,3}};
  if(freshPad.release()||!(freshPad.owner==oldPad))bashHeld=false;
  check(!bashHeld,"another pad's pressed button cannot extend an ADS bash hold");
 }
 {GunInputContext c;c.observe(99,3);const auto delayedEpoch=c.epoch;
  PhysicalPrimary h;h.input((std::uint64_t(2)<<32)|10,true,false,c);
  if(h.reconcile(true,!hazeHardware::Snapshot{}.release()))c.invalidate();
  check(!c.accepts(delayedEpoch,99),"physical cancellation fences an already queued Down task from the old lease");
 }
 std::vector<float> packet(29,0.f);packet[4]=packet[5]=1;packet[10]=45;
 packet[18]=packet[21]=1;packet[27]=5;
 for(unsigned key=266;key<282;++key){
  packet[10]=static_cast<float>(key);packet[28]=static_cast<float>(key);
  check(settingsReady(packet),"same persisted MCM packet accepts all standard pad mappings");
 }
 for(float key:{-1.f,0.f,255.f,256.f,265.f,282.f,281.5f}){
  packet[10]=key;packet[28]=0;check(!settingsReady(packet),"MCM key packet rejects invalid/unassigned/fractional reload code");
 }
 for(unsigned state=0;state<=5;++state)check(fullyDrawn(state)==(state==3),"only fully drawn may fire; sheathing 4/5 denied");
 for(bool general:{false,true})for(bool shotgun:{false,true})for(int loaded:{0,1,7,20})
 for(bool reload:{false,true})for(bool cycle:{false,true})for(bool fault:{false,true}){
  const bool allowed=nativePrimaryAllowed(general,shotgun,loaded,reload,cycle,fault);
  check(allowed==(general&&loaded>0&&!reload&&!cycle&&!fault),"native down blocks every unavailable gun (user decision A, 2026-11-17)");
 }
 {   // user decision A: an empty non-shotgun gun's held down never reaches the engine; Haze keeps the raw edge
  GunInputContext context;context.observe(10,3);NativePrimaryGesture native;std::unordered_set<std::uint64_t> cycleKeys;
  check(routePrimaryGesture(native,cycleKeys,1,true,false,context,nativePrimaryAllowed(true,false,0,false,false,false),false),"empty rifle down is fenced");
  native.nativeDown();check(!native.delivered&&!native.cleanup,"a fenced empty rifle down owes no attackStop");
  check(routePrimaryGesture(native,cycleKeys,1,false,true,context,true,false),"its physical up stays suppressed");
  check(!routePrimaryGesture(native,cycleKeys,1,true,false,context,nativePrimaryAllowed(true,false,1,false,false,false),false),"a loaded rifle down still reaches the engine");
 }
 for(bool reload:{false,true})for(bool cycle:{false,true}){
  GunInputContext context;context.observe(10,3);NativePrimaryGesture native;
  std::unordered_set<std::uint64_t> cycleKeys;Trigger trigger;
  const bool allowed=nativePrimaryAllowed(true,true,0,reload,cycle,false);
  check(routePrimaryGesture(native,cycleKeys,1,true,false,context,allowed,true),"empty shotgun down cannot start native attack animation");
  trigger.input(true,context.accepts(context.epoch,10));
  check(!native.delivered&&!native.cleanup,"blocked empty click never owes attackStop over a reload or pump");
  check(routePrimaryGesture(native,cycleKeys,1,false,true,context,true,true),"shell insertion finishing mid-click cannot revive its cancelled native up");
  trigger.input(false,context.accepts(context.epoch,10));
  check(trigger.wants(FireMode::semi,false),"Haze still receives raw edge for dry fire or reload/pump resume");
  check(!trigger.wants(FireMode::semi,false),"raw edge handled once without a native second shot");
  check(!routePrimaryGesture(native,cycleKeys,1,true,false,context,nativePrimaryAllowed(true,true,1,false,false,false),true),"a fresh click after a successful shell load keeps native aim");
 }
 {
  GunInputContext context;context.observe(10,3);Trigger trigger;bool held=false,armed=true;
  const auto queuedEpoch=context.epoch;
  context.invalidate(); // shell cancel advances epoch inside the queued down task
  recordPrimaryEdge(trigger,held,armed,true,false,true);
  check(!context.accepts(queuedEpoch,10),"same-batch up captured before reload cancel is stale");
  check(!held&&!armed&&!trigger.down&&!trigger.tap,"stale up cannot strand a reload-cancelling down");
  check(!trigger.wants(FireMode::semi,held),"consumed reload cancel does not fire a release shot");
  recordPrimaryEdge(trigger,held,armed,true,true,false);
  recordPrimaryEdge(trigger,held,armed,false,true,false);
  check(!held&&armed&&trigger.wants(FireMode::semi,false),"next fresh completed click fires after cancelled loading");
  check(!trigger.wants(FireMode::semi,false),"following click remains single-shot");
 }
 for(auto mode:{FireMode::semi,FireMode::bolt}){
  GunInputContext context;Trigger trigger;
  check(context.observe(10,3),"new draw owns an input epoch");auto pressEpoch=context.epoch;
  trigger.input(true,context.accepts(pressEpoch,10));
  check(context.observe(10,4),"want-to-sheathe invalidates release gesture before animation finishes");trigger={};
  check(!context.accepts(pressEpoch,10),"queued pre-holster press rejected");
  trigger.input(false,context.accepts(context.epoch,10));
  check(!trigger.wants(mode,false),"release during holster never fires");
  context.observe(10,5);context.observe(10,0);context.observe(10,3);trigger={};
  trigger.input(false,context.accepts(context.epoch,10));
  check(!trigger.wants(mode,false),"release after re-draw cannot borrow old press");
  const auto fresh=context.epoch;trigger.input(true,context.accepts(fresh,10));trigger.input(false,context.accepts(fresh,10));
  check(trigger.wants(mode,false)&&!trigger.wants(mode,false),"fresh completed gesture fires exactly once");
  context.invalidate();trigger={};
  check(!context.accepts(fresh,10),"begin-sheathe/equipment event invalidates even before state byte changes");
  trigger.input(false,false);trigger.input(true,context.accepts(context.epoch,10));trigger.input(false,true);
  check(trigger.wants(mode,false),"a dropped old up cannot leave the next fresh press stuck");
 }
 {
  GunInputContext context;context.observe(10,3);
  NativePrimaryGesture native;
  check(!native.input(1,true,false,context,true),"valid Haze primary down reaches original handler");native.nativeDown();
  check(native.delivered,"native gesture remembers only its own delivered down");
  native.cancel();context.invalidate();
  check(native.cleanup,"Ready Weapon requests native held cleanup before state changes");
  native.cleaned();
  check(native.input(1,false,false,context,true),"held input after Ready Weapon stays suppressed");
  check(native.input(1,false,true,context,true),"cancelled native release cannot launch after holster");
  check(!native.down&&!native.cleanup,"cancelled gesture ends after physical up");
  check(!native.input(1,true,false,context,true),"new click after cancelled gesture works normally");native.nativeDown();
  check(!native.input(1,false,true,context,true),"valid native release retains ordinary animation processing");
  check(!native.cleanup,"normal release does not require destructive held cleanup");
  native.input(1,true,false,context,true);native.nativeDown();native.cancel();native.cleaned();
  check(native.down&&!native.active()&&!native.cleanup,"menu-lost up keeps cancellation fence but never impersonates active aim");
  check(native.input(1,false,true,context,true),"late up after menu still cannot fire");
 }
 for(unsigned state:{0u,4u,5u}){
  GunInputContext context;context.observe(10,3);NativePrimaryGesture native;
  native.input(1,true,false,context,true);native.nativeDown();context.observe(10,state);native.observe(context);
  check(native.cancelled&&native.cleanup,"each actual holster phase cancels native gesture");
  check(native.input(1,false,true,context,true),"native up stays suppressed in each holster phase");
 }
 for(auto mode:{FireMode::automatic,FireMode::semi}){
  GunInputContext context;context.observe(10,3);NativePrimaryGesture native;Trigger trigger;
  check(!native.input(1,true,false,context,true,true),"shotgun down retains native aim");native.nativeDown();trigger.input(true,true);
  check(!native.input(1,false,false,context,true,true),"shotgun hold retains native aim");
  check(native.input(1,false,true,context,true,true),"shotgun release never reaches native crossbow handler");
  // DrawInput restores the original event before Haze's sink sees it. Native
  // cancellation must not invalidate the independent custom trigger epoch.
  trigger.input(false,context.accepts(context.epoch,10));
  check(trigger.wants(mode,false)==(mode==FireMode::semi),"custom semi release survives; automatic release stops fire");
  check(!trigger.wants(mode,false),"one physical release cannot create two custom shots");
  check(native.cleanup&&native.ownedReleaseCleanup&&!native.down,"owned native held cleanup survives up reset");
  check(!native.mayStopGraph(true),"release cannot interrupt an owned shot tail pump or reload");
  check(native.mayStopGraph(false),"idle release can stop the native aim graph");
  native.cleaned();check(!native.cleanup&&!native.ownedReleaseCleanup,"owned cleanup is consumed exactly once");
  check(!native.input(1,true,false,context,true,false),"next normal gun down remains unchanged");native.nativeDown();
  check(!native.input(1,false,true,context,true,false),"next normal gun release remains unchanged");
 }
 for(bool shotgun:{false,true}){
  GunInputContext context;context.observe(10,3);NativePrimaryGesture native;
  std::unordered_set<std::uint64_t> cycleKeys;
  check(!routePrimaryGesture(native,cycleKeys,1,true,false,context,true,shotgun),"fresh pump-resume down reaches the cycle interceptor");
  cycleKeys.insert(1); // interceptCycleAim consumed down; nativeDown was not delivered.
  check(routePrimaryGesture(native,cycleKeys,1,false,true,context,true,shotgun),"pump-resume up remains suppressed for the native handler");
  check(cycleKeys.empty()&&!native.cleanup,"pump-resume release clears its fence without touching undelivered native down");
  check(!routePrimaryGesture(native,cycleKeys,1,true,false,context,true,shotgun),"next ordinary aim is never stuck behind the old pump fence");native.nativeDown();
  check(routePrimaryGesture(native,cycleKeys,1,false,true,context,true,shotgun)==shotgun,"following aim release preserves the correct weapon policy");
  check(cycleKeys.empty(),"native release early return cannot leak pump key ownership");
 }
 {
  GunInputContext context;context.observe(10,3);NativePrimaryGesture native;
  native.input(1,true,false,context,true,true);native.nativeDown();native.cancel();context.invalidate();
  check(native.input(1,false,true,context,true,true),"holster cancellation wins over shotgun release ownership");
  check(native.cleanup&&!native.ownedReleaseCleanup&&native.mayStopGraph(true),"holster cleanup still stops abandoned native graph");
  native.cleaned();native.input(1,true,false,context,true,true);native.nativeDown();
  check(!native.input(2,false,true,context,true,true)&&native.active(),"different physical key cannot cancel owned aim");
  native.reset();check(!native.cleanup&&!native.ownedReleaseCleanup,"load drops shotgun cleanup ownership");
 }
 {
  GunInputContext context;context.observe(10,3);NativePrimaryGesture native;
  native.input(1,true,false,context,true);native.nativeDown();context.observe(20,3);native.observe(context);
  check(native.input(1,false,true,context,true),"equip another gun never inherits native release");
  native.cleaned();native.input(1,true,false,context,true);native.nativeDown();
  context.invalidate();native.observe(context);
  check(native.input(1,false,true,context,true),"same gun equip/menu epoch cancels native release");
  context.observe(0,3);
  check(!native.input(1,true,false,context,true),"fresh other-weapon primary always passes through");
  check(!native.cleanup,"old owed cleanup cannot clear a fresh other-weapon gesture");
  check(!native.input(1,false,true,context,true),"other-weapon up always passes through");
  context.observe(10,3);
  check(native.input(1,true,false,context,false),"primary down in Ready Weapon batch is suppressed before engine draw state changes");
  check(native.input(1,false,true,context,true),"Ready Weapon batch cancelled fresh down also suppresses its later up");
  native.reset();check(!native.down&&!native.cleanup,"load/revert drops native gesture ownership");
 }
 {
  GunInputContext context;context.observe(10,3);const auto old=context.epoch;
  context.observe(20,3);check(!context.accepts(old,10)&&!context.accepts(old,20),"same draw state with different weapon rejects stale mouse task");
  context.invalidate();check(!context.accepts(old,20),"same weapon re-equipment starts a new gesture epoch");
  const auto current=context.epoch;check(context.accepts(current,20),"latest exact weapon epoch accepted");
  context.reset();check(!context.accepts(current,20),"load/revert destroys transient input ownership");
 }
 {
  DrawReadyRecovery recovery;
  recovery.observe(0,false);check(!recovery.advance(10,true,true,true),"other weapons never get graph cleanup");
  recovery.observe(10,false);check(!recovery.advance(10,true,true,true),"holstered gun never gets graph cleanup");
  recovery.observe(10,true);
  for(int i=0;i<4;++i)check(!recovery.advance(.1,true,true,true),"fully drawn transient attached state remains untouched before half a second");
  check(recovery.advance(.11,true,true,true),"one cleanup attempt after half a second fully drawn idle");
  recovery.verify(1);check(recovery.verifyPersistent(.1,1,true,true),"unchanged stale state reaches narrow fallback");recovery.action();
  for(int i=0;i<100;++i)check(!recovery.advance(.1,true,true,true),"completed fallback retires the draw lease");
  recovery.observe(10,false);recovery.observe(10,true);recovery.action();
  check(!recovery.advance(10,true,true,true),"a real attack/aim gesture retires the entire draw lease");
  recovery.observe(20,true);check(!recovery.advance(1,false,true,true),"a held but rejected action pauses recovery");
  for(int i=0;i<4;++i)check(!recovery.advance(.1,true,true,true),"rejected attempt cannot steal the next idle cleanup");
  check(recovery.advance(.11,true,true,true),"stuck BowAttached can recover after rejected aim/bash ends");
  recovery.observe(30,true);recovery.action();
  check(!recovery.advance(10,true,true,true),"accepted shot/reload/bash explicitly retires recovery");
  recovery.observe(20,false);recovery.observe(20,true);
  for(int i=0;i<40;++i)check(!recovery.advance(.1,true,false,true),"foreign camera/disabled fighting controls/stagger never bypassed");
  for(int i=0;i<4;++i)check(!recovery.advance(.1,true,true,true),"safe settlement restarts after unsafe context");
  check(recovery.advance(.11,true,true,true),"safe drawn recovery becomes available once");
  recovery.observe(30,true);
  for(int i=0;i<3;++i)check(!recovery.advance(.1,true,true,true),"a menu may interrupt the settlement window");
  recovery.pause();
  for(int i=0;i<4;++i)check(!recovery.advance(.1,true,true,true),"menu returns require a new safe settlement window");
  check(recovery.advance(.11,true,true,true),"menu pause does not lose a newly equipped gun's recovery lease");
  recovery.observe(40,true);
  for(double dt:{-1.,0.,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()})check(!recovery.advance(dt,true,true,true),"invalid clock cannot cause recovery");
  check(!recovery.advance(100,true,true,true),"a stall contributes at most 250ms");
  recovery.reset();check(!recovery.advance(10,true,true,true),"save/load cleanup cannot leak old draw lease");
 }
 {
  DrawReadyRecovery recovery;recovery.observe(10,true);recovery.verify(5);
  check(!recovery.verifyPersistent(.05,5,true,true),"accepted attackStop waits for later actual update state");
  check(recovery.verifyPersistent(.05,5,true,true),"unchanged idle BowAttached permits one narrow fallback");
  for(int i=0;i<40;++i)check(!recovery.verifyPersistent(.1,5,true,true),"persistent fallback never repeats each frame");
  recovery.verify(5);check(!recovery.verifyPersistent(.2,5,true,false),"None or any different attack state cancels fallback");
  check(!recovery.verification,"graph actual termination consumes verification without actor write");
  recovery.verify(5);check(!recovery.verifyPersistent(.2,6,true,true),"new equipment/draw/input epoch discards stale fallback");
  recovery.verify(5);check(!recovery.verifyPersistent(.2,5,false,true),"fresh aim/reload/power/bash/dodge/foreign control discards fallback");
  recovery.verify(5);recovery.pause();check(!recovery.verifyPersistent(.2,5,true,true),"raw new input/menu explicitly discards verification");
  recovery.verify(5);recovery.observe(20,true);check(!recovery.verifyPersistent(.2,5,true,true),"same epoch number cannot clear a newly selected weapon");
 }
 {
  DrawReadyRecovery recovery;recovery.observe(50,true);
  // Normal first frames must not discard recovery of a later stuck state.
  for(int i=0;i<60;++i)check(!recovery.advance(.1,true,true,false),"normal None state never consumes a draw lease");
  check(recovery.pending&&recovery.attempts==0,"late attached state still has all attempts");
  for(int i=0;i<4;++i)check(!recovery.advance(.1,true,true,true),"late attached state must itself settle safely");
  check(recovery.advance(.11,true,true,true)&&recovery.pending&&recovery.attempts==1,"late attached state gets a recovery attempt");
  // Simulate a graph rejection: no verification is armed, so retry is allowed.
  for(int i=0;i<4;++i)check(!recovery.advance(.1,true,true,true),"rejected graph request is rate limited");
  check(recovery.advance(.11,true,true,true)&&recovery.attempts==2,"graph rejection does not lose recovery");
  recovery.verify(12);
  check(!recovery.advance(1,true,true,true),"no new graph attempt during verification");
  check(!recovery.verifyPersistent(.2,12,false,true)&&recovery.pending,"temporary unsafe state discards verification but retains recovery");
  for(int i=0;i<4;++i)check(!recovery.advance(.1,true,true,true),"interrupted verification must settle again");
  check(recovery.advance(.11,true,true,true)&&recovery.attempts==3,"verification interruption can retry within the budget");
  recovery.pause();
  for(int i=0;i<100;++i)check(!recovery.advance(.1,true,true,true),"pause cannot reset the three-attempt graph budget");
  recovery.observe(60,true);check(recovery.attempts==0,"another weapon gets a fresh recovery budget");
  for(int i=0;i<4;++i)check(!recovery.advance(.1,true,true,true),"new weapon requires its own safe settlement");
  check(recovery.advance(.11,true,true,true),"new weapon can attempt recovery");
  recovery.verify(15);
  check(!recovery.verifyPersistent(.2,15,true,false)&&recovery.pending,"graph reaching None does not clear actor fields or hide a later recurrence");
  for(int i=0;i<4;++i)check(!recovery.advance(.1,true,true,true),"recurrence requires a new safe half second");
  check(recovery.advance(.11,true,true,true),"same-draw recurrence remains eligible before an owned action");
  recovery.verify(15);check(recovery.verifyPersistent(.1,15,true,true),"persistent exact attached state permits fallback");
  recovery.action();
  for(int i=0;i<100;++i)check(!recovery.advance(.1,true,true,true),"caller retires recovery before its single actor-state fallback");
  recovery.observe(70,true);
  for(int i=0;i<3;++i)check(!recovery.advance(.1,true,true,true),"interrupted state has not settled yet");
  check(!recovery.advance(.1,true,true,false),"a different attack state breaks attached settlement");
  for(int i=0;i<4;++i)check(!recovery.advance(.1,true,true,true),"transient attached state cannot borrow an old settlement");
  recovery.action();check(!recovery.advance(5,true,true,true),"real shot reload or dodge still cancels all retries");
 }
 {
  DrawReadyRecovery recovery;recovery.observe(80,true);
  for(int i=0;i<3;++i)check(!recovery.advance(.125,true,true,true),"375ms of continuous attached idle is insufficient");
  check(recovery.advance(.125,true,true,true),"exact 500ms boundary can request graph cleanup");
  check(recovery.attempts==1&&recovery.settledUpdates==0,"each graph request consumes and clears its own observation window");
  recovery.verify(20);
  check(!recovery.verifyPersistent(.0625,20,true,true),"shorter initial settlement does not skip later graph verification");
  check(recovery.verifyPersistent(.0625,20,true,true),"unchanged state still needs at least 100ms after graph acceptance");
  recovery.action();recovery.observe(90,true);
  check(!recovery.advance(100,true,true,true),"one long frame cannot recover immediately");
  check(!recovery.advance(100,true,true,true),"two long frames cannot bypass the three-update observation guard");
  check(recovery.advance(.01,true,true,true),"a third safe update may complete the capped long-frame observation");
  recovery.observe(91,true);
  recovery.advance(.25,true,true,true);recovery.advance(.25,true,true,true);recovery.pause();
  check(recovery.settled==0&&recovery.settledUpdates==0,"an interruption clears elapsed time and update count together");
  check(!recovery.advance(.25,true,true,true)&&!recovery.advance(.25,true,true,true),"recovery after interruption cannot borrow previous stable updates");
  check(recovery.advance(.01,true,true,true),"full new stable observation is required after interruption");
  recovery.observe(92,true);
  for(double dt:{-1.,0.,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()})
   check(!recovery.advance(dt,true,true,true)&&recovery.settledUpdates==0,"invalid deltas never count as safe actual updates");
  for(int i=0;i<3;++i)check(!recovery.advance(.125,true,true,true),"invalid deltas cannot advance the 500ms boundary");
  recovery.observe(92,false);recovery.observe(92,true);
  check(recovery.settled==0&&recovery.settledUpdates==0,"redraw drops the old timing and samples");
 }
 for(int fps:{15,30,60,144}){
  DrawReadyRecovery recovery;recovery.observe(100,true);
  const double dt=1./fps;double elapsed=0;unsigned samples=0;bool requested=false;
  while(elapsed<.7&&!requested){
   elapsed+=dt;++samples;requested=recovery.advance(dt,true,true,true);
   if(elapsed<.5-1e-9)check(!requested,"no supported frame rate recovers before half a second of safe idle");
  }
  check(requested&&elapsed>=.5-1e-9&&elapsed<=.5+dt+1e-9&&samples>=3,"continuous safe idle requests recovery within one update of 500ms");
  check(recovery.pending&&recovery.attempts==1,"shorter delay still retains the bounded verification/retry lease");
 }
 {
  using Result=ReleasedAimCleanup::Result;
  GunInputContext context;context.observe(10,3);NativePrimaryGesture native;ReleasedAimCleanup graph;
  // Reproduce the actual lost-cleanup path: the owned release suppresses a
  // native crossbow shot, but its own Fire/post-shot tail has not settled.
  native.input(1,true,false,context,true,true);native.nativeDown();
  check(native.input(1,false,true,context,true,true)&&native.cleanup,"owned up suppresses only the native release and owes held cleanup");
  check(!native.mayStopGraph(true),"regression reproducer: active owned shot prevents immediate attackStop");
  unsigned heldResets=0;
  if(native.cleanup){++heldResets;check(graph.arm(context,9,false),"separate graph debt armed before one-time native cleanup");native.cleaned();}
  check(!native.cleanup&&!native.ownedReleaseCleanup&&graph.pending,"native cleanup alone forgets graph debt; new independent lease retains it");
  for(int i=0;i<20;++i){
   if(native.cleanup)++heldResets;
   check(graph.advance(.05,context,9,false,true,true,true,10)==Result::none,"pending Fire/reload/pump/tail waits without cancelling the owned motion");
  }
  check(heldResets==1&&graph.attempts==0,"native held reset is once-only throughout deferred graph wait");
  check(graph.advance(.051,context,9,false,false,true,true,10)==Result::none,"owned action completion still needs safe idle observation");
  check(graph.advance(.051,context,9,false,false,true,true,10)==Result::stopGraph,"after pending action settles its forgotten stop is finally requested");
  check(graph.verifying&&graph.attempts==1,"accepted graph event is not immediately treated as completed state");
  check(graph.advance(.05,context,9,false,false,true,true,10)==Result::none,"later update verifies state without repeated held-bit reset");
  check(graph.advance(.05,context,9,false,false,true,true,0)==Result::completed&&!graph.pending,"actual None state completes only this released gesture");
  for(int i=0;i<100;++i)check(graph.advance(.1,context,9,false,false,true,true,10)==Result::none,"completed release cannot clear later aim or replay graph requests");
 }
 {
  using Result=ReleasedAimCleanup::Result;
  GunInputContext context;context.observe(10,3);ReleasedAimCleanup graph;graph.arm(context,9,false);
  for(unsigned attempt=1;attempt<=ReleasedAimCleanup::maxAttempts;++attempt){
   check(graph.advance(.051,context,9,false,false,true,true,10)==Result::none,"each retry needs a fresh idle window");
   check(graph.advance(.051,context,9,false,false,true,true,10)==Result::stopGraph&&graph.attempts==attempt,"persistent BowDrawn requests at most one stop per window");
   check(graph.advance(.051,context,9,false,false,true,true,10)==Result::none,"verification cannot request another graph stop in the same observation");
   const auto result=graph.advance(.051,context,9,false,false,true,true,10);
   check(result==(attempt==ReleasedAimCleanup::maxAttempts?Result::exhausted:Result::persistent),"unchanged state is recorded; three attempts exhaust the budget");
  }
  for(int i=0;i<100;++i)check(graph.advance(.1,context,9,false,false,true,true,10)==Result::none,"exhausted lease never writes actor state or loops each frame");
  graph.arm(context,9,false);
  for(unsigned i=0;i<3;++i){
   graph.advance(.051,context,9,false,false,true,true,10);
   check(graph.advance(.051,context,9,false,false,true,true,10)==Result::stopGraph,"owned action interruptions preserve the total retry count");
   check(graph.advance(.1,context,9,false,true,true,true,10)==Result::none,"a renewed owned tail waits without graph interruption");
  }
  check(graph.advance(.1,context,9,false,false,true,true,10)==Result::exhausted&&graph.attempts==3,"an interrupted third verification cannot enable a fourth request");
 }
 {
  using Result=ReleasedAimCleanup::Result;
  GunInputContext context;context.observe(10,3);ReleasedAimCleanup graph;NativePrimaryGesture native;
  for(bool foreignIdle:{false,true}){
   graph.arm(context,9,false);
   check(graph.advance(.2,context,9,false,false,foreignIdle,!foreignIdle,10)==Result::cancelled&&!graph.pending,"offhand/bash/new native aim or foreign controls cancel rather than being stopped");
  }
  graph.arm(context,9,false);context.invalidate();
  check(graph.advance(.2,context,9,false,false,true,true,10)==Result::cancelled,"menu/reload interruption or same-gun new equip epoch cancels old release");
  graph.arm(context,9,false);context.observe(20,3);
  check(graph.advance(.2,context,9,false,false,true,true,10)==Result::cancelled,"a different equipped firearm does not borrow the graph debt");
  graph.arm(context,9,false);context.observe(20,4);
  check(graph.advance(.2,context,9,false,false,true,true,10)==Result::cancelled,"sheathing never receives a deferred aim stop");context.observe(20,3);
  graph.arm(context,9,false);
  check(graph.advance(.2,context,0,false,false,true,true,10)==Result::cancelled,"perspective change cancels the original graph context");
  graph.arm(context,9,false);
  check(graph.advance(.2,context,9,true,false,true,true,10)==Result::cancelled,"sneak posture change cancels the original graph context");
  graph.arm(context,9,false);graph.reset();context.reset();
  check(graph.advance(.2,context,9,false,false,true,true,10)==Result::none,"save/load reset discards all transient graph ownership");context.observe(20,3);
  native.input(1,true,false,context,true,true);native.nativeDown();native.input(1,false,true,context,true,true);
  native.abandonReleaseGraph();
  check(native.cleanup&&native.ownedReleaseCleanup&&native.ownedReleaseGraphCancelled,"foreign offhand during postponed held cleanup prevents late graph re-arming");
  native.cleaned();check(!native.cleanup&&!native.ownedReleaseGraphCancelled,"foreign cancellation never creates repeating native held cleanup");
  native.input(1,true,false,context,true,true);native.nativeDown();native.input(1,false,true,context,true,true);
  check(native.cleanup&&!native.ownedReleaseGraphCancelled,"a later fresh release can own its own cleanup normally");
 }
 {
  using Result=ReleasedAimCleanup::Result;
  GunInputContext context;context.observe(10,3);ReleasedAimCleanup graph;NativePrimaryGesture native;Trigger trigger;
  // Routing runs before Haze's raw-event sink. A same-batch down/up arms the
  // NEW release only once; the sink's queued up can arrive on a later frame.
  graph.reset();native.input(1,true,false,context,true,true);native.nativeDown();trigger.input(true,true);
  native.input(1,false,true,context,true,true);graph.arm(context,9,false);native.cleaned();
  check(trigger.down&&graph.advance(.2,context,9,false,true,true,true,10)==Result::none&&graph.pending,"queued old up waits without losing the new release lease");
  trigger.input(false,true);check(!trigger.wants(FireMode::automatic,false),"automatic release does not generate an extra custom shot");
  graph.reset(); // fresh native down cancels the prior release before next aim.
  native.input(1,true,false,context,true,true);native.nativeDown();trigger.input(true,true);
  for(int i=0;i<100;++i)check(graph.advance(.1,context,9,false,false,true,true,10)==Result::none,"continuing automatic fire and native held aim are never graph-stopped");
  check(native.active()&&trigger.wants(FireMode::automatic,true),"new automatic hold retains its normal shot cadence");
  native.input(1,false,true,context,true,true);graph.arm(context,9,false);native.cleaned();trigger.input(false,true);
  check(graph.pending&&!native.cleanup,"the new automatic release creates a fresh one-time debt");
  for(auto mode:{FireMode::semi,FireMode::bolt}){
   trigger={};trigger.input(true,true);trigger.input(false,true);
   check(trigger.wants(mode,false)&&!trigger.wants(mode,false),"deferred graph cleanup does not change semi/bolt single-release shot semantics");
  }
 }
 {
  using Result=ReleasedAimCleanup::Result;
  GunInputContext context;context.observe(10,3);ReleasedAimCleanup graph;
  for(unsigned state:{1u,2u,3u,4u,5u,6u,7u,11u,12u,13u,14u,15u,16u,17u}){
   graph.arm(context,9,false);
   check(graph.advance(.2,context,9,false,false,true,true,state)==Result::cancelled,"real melee/bash/release/fire states cannot be overwritten by a stale aim lease");
  }
  // r20: fire released while ADS is held: the lease waits (even past the 8 s life) and runs after ADS ends.
  graph.arm(context,9,false);
  for(int i=0;i<60;++i)check(graph.advance(.25,context,9,false,false,true,true,10,true,true)==Result::none,"held ADS pauses the released-aim lease");
  check(graph.pending&&graph.age==0,"held ADS neither cancels nor ages the lease");
  // r22: the held aim button reports "not safe" / "not idle"; that must not cancel a paused lease either.
  {ufg::ReleasedAimCleanup held;held.arm(context,9,false);
   for(int i=0;i<8;++i)check(held.advance(.25,context,9,false,false,false,false,1,true,true)==Result::none,"held aim button does not cancel the shotgun lease");
   held.advance(.051,context,9,false,false,true,true,1,true);
   check(held.advance(.051,context,9,false,false,true,true,1,true)==Result::stopGraph,"the shotgun lease settles after the aim button is released");}
  graph.advance(.051,context,9,false,false,true,true,10,true);
  check(graph.advance(.051,context,9,false,false,true,true,10,true)==Result::stopGraph,"after ADS ends the drawn-bow state is returned");
  // held ADS-button repeats (off-hand pressed, ADS gesture) no longer discard the lease.
  check(!ufg::inputDiscardsReleasedAim(false,true,true),"a held ADS button keeps the released-aim lease");
  check(ufg::inputDiscardsReleasedAim(false,true,false),"a real off-hand (block) press discards the lease");
  check(ufg::inputDiscardsReleasedAim(true,false,false)&&ufg::inputDiscardsReleasedAim(true,true,true),"a fresh primary down discards the lease");
  check(!ufg::inputDiscardsReleasedAim(false,false,true)&&!ufg::inputDiscardsReleasedAim(false,false,false),"button up keeps the lease");
  // shotguns release from state 1 (Saiga-12/AA12 ADS shot); other guns still cancel on it.
  graph.arm(context,9,false);graph.advance(.051,context,9,false,false,true,true,1,true);
  check(graph.advance(.051,context,9,false,false,true,true,1,true)==Result::stopGraph,"shotgun state 1 after an ADS shot is a released aim");
  graph.arm(context,9,false);
  check(graph.advance(.051,context,9,false,false,true,true,2,true)==Result::cancelled,"a shotgun swing/bash state still belongs to someone else");
  for(unsigned state:{8u,9u,10u}){
   graph.arm(context,9,false);graph.advance(.051,context,9,false,false,true,true,state);
   check(graph.advance(.051,context,9,false,false,true,true,state)==Result::stopGraph,"only idle released-native-aim states qualify for graph finish");
  }
  graph.arm(context,9,false);
  for(double dt:{-1.,0.,std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity()})check(graph.advance(dt,context,9,false,false,true,true,10)==Result::none&&graph.attempts==0,"invalid time cannot create a graph stop");
  check(graph.advance(100,context,9,false,false,true,true,10)==Result::none,"one long frame cannot skip two idle observations");
  graph.arm(context,9,false);
  for(int i=0;i<31;++i)check(graph.advance(.25,context,9,false,true,true,true,10)==Result::none,"a legitimate long-running owned action is never forcibly stopped");
  check(graph.advance(.25,context,9,false,true,true,true,10)==Result::exhausted&&graph.attempts==0,"eight-second life limit drops the debt without interrupting a stuck owned action");
 }
 // F03: only the melee states are fenced; none, bash and every bow state are not.
 for(unsigned s=0;s<20;++s)check(foreignMeleeAttack(s,false)==(s>=1&&s<=5),"melee attack fence covers exactly draw..follow-through");
 // R01: a shotgun's ADS residue (state 1) is not fenced; its 2..5 still are. The lease keeps preserving it.
 for(unsigned s=0;s<20;++s)check(foreignMeleeAttack(s,true)==(s>=2&&s<=5),"shotgun state 1 (ADS aim residue) is never fenced");
 {
  GunInputContext c;c.observe(10,3);ReleasedAimCleanup lease;
  lease.arm(c,9,false);
  check(lease.advance(.25,c,9,false,false,false,false,1,true,true)==ReleasedAimCleanup::Result::none&&lease.pending&&!foreignMeleeAttack(1,true),
        "held shotgun ADS: the lease keeps state 1 and the fence leaves it");
  lease.arm(c,9,false);
  check(lease.advance(.25,c,9,false,true,true,true,1,true,false)==ReleasedAimCleanup::Result::none&&lease.pending&&!foreignMeleeAttack(1,true),
        "shotgun owned action: the lease keeps state 1 and the fence leaves it");
  lease.arm(c,9,false);
  check(lease.advance(.25,c,9,false,false,true,true,1,false,false)==ReleasedAimCleanup::Result::cancelled&&foreignMeleeAttack(1,false),
        "a non-shotgun state 1 is melee for both rules");
 }
 std::cout<<"PASS: "<<checks<<" gun input/draw lifecycle regressions\n";
}
