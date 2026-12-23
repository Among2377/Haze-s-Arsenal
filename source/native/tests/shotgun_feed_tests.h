#include "../src/ShotgunFeedPolicy.h"
#include "../src/GunInputPolicy.h"
void feedExitAndInterrupt(){
 // Regression: the old .1-second dispatch re-entered a .2-second outgoing
 // blend. Two views and different update rates use the actual exit policy.
 for(auto view:{View::FirstPerson,View::ThirdPerson}){
  auto ctx=first;ctx.view=view;
  FeedExit exit;exit.begin(ctx);
  REQUIRE(!exit.advance(ctx,.10));REQUIRE(!exit.advance(ctx,.10));
  REQUIRE(exit.active()&&exit.advance(ctx,.05));exit.clear();REQUIRE(!exit.active());
  for(double dt:{1./240,1./60,1./30,.1,.25,.8}){
   exit.begin(ctx);double elapsed=0;int frames=0;
   while(true){elapsed+=std::min(dt,.25);++frames;bool ready=exit.advance(ctx,dt);
    REQUIRE(ready==(elapsed+1e-9>=.25&&frames>=2));if(ready)break;REQUIRE(frames<100);
   }
  }
  auto bad=ctx;++bad.session;exit.begin(ctx);REQUIRE(!exit.matches(bad)&&!exit.advance(bad,1));
  bad=ctx;++bad.weapon;REQUIRE(!exit.matches(bad));bad=ctx;bad.equipped=false;REQUIRE(!exit.matches(bad));
  bad=ctx;bad.view=view==View::FirstPerson?View::ThirdPerson:View::FirstPerson;REQUIRE(!exit.matches(bad));
  REQUIRE(!exit.advance(ctx,0)&&!exit.advance(ctx,-1)&&!exit.advance(ctx,NAN));
  exit.clear();REQUIRE(!exit.advance(ctx,1));
  for(auto action:{ActionType::Pump,ActionType::Automatic})for(int initial=0;initial<7;++initial){
   for(int stock:{7,23})for(int interruptedAfter=0;interruptedAfter<=7-initial;++interruptedAfter){
    ReloadState r;PumpState pump;int loaded=initial;REQUIRE(r.start(ctx,ReloadType::ShellByShell,loaded,7,stock));
    ShellToken old;
    for(int i=0;i<interruptedAfter;++i){
     old=r.beginInsertion(ctx,loaded,7,stock);REQUIRE(r.insert(old,ctx,loaded,7,stock));
     // Final insert proves full even when its End annotation is missing.
     if(feedLimitReached(loaded,7,stock))break;
     REQUIRE(r.finishInsertion(old,ctx));
    }
    r.cancel();exit.begin(ctx);pump.restore(action,action==ActionType::Pump,ctx);
    REQUIRE(loaded==initial+interruptedAfter);REQUIRE(!r.insert(old,ctx,loaded,7,stock));
    REQUIRE(fireAllowed(ctx,r,pump)==(action==ActionType::Automatic));
    if(action==ActionType::Pump){auto p=pump.begin(ctx);REQUIRE(p.generation);REQUIRE(!pump.canFire(ctx));REQUIRE(pump.complete(p,ctx));}
    REQUIRE(loaded==initial+interruptedAfter&&pump.canFire(ctx));
   }
  }
 }
 for(int stock=1;stock<=7;++stock){
  ReloadState r;int n=0;REQUIRE(r.start(first,ReloadType::ShellByShell,n,7,stock));
  while(n<stock){auto s=r.beginInsertion(first,n,7,stock);REQUIRE(r.insert(s,first,n,7,stock));
   REQUIRE(feedLimitReached(n,7,stock)==(n==stock));if(n<stock)REQUIRE(r.finishInsertion(s,first));
  }
  r.cancel();REQUIRE(n==stock);
 }
 REQUIRE(!feedLimitReached(0,7,4)&&!feedLimitReached(8,7,20)&&!feedLimitReached(3,7,2));
 // Tap and hold interruptions never turn their late release into a shot.
 for(auto mode:{ufg::FireMode::semi,ufg::FireMode::automatic}){
  ufg::GunInputContext input;input.observe(first.weapon,3);auto epoch=input.epoch;
  ufg::Trigger t;bool held=true,armed=true;t.input(true,true);input.invalidate();
  ufg::recordPrimaryEdge(t,held,armed,true,false,true);
  REQUIRE(!input.accepts(epoch,first.weapon)&&!held&&!armed&&!t.down);
  ufg::recordPrimaryEdge(t,held,armed,false,true,false);
  REQUIRE(!t.wants(mode,held&&armed));
  ufg::recordPrimaryEdge(t,held,armed,true,true,false);
  if(mode==ufg::FireMode::automatic)REQUIRE(t.wants(mode,held&&armed));
  ufg::recordPrimaryEdge(t,held,armed,false,true,false);
  if(mode==ufg::FireMode::semi)REQUIRE(t.wants(mode,held&&armed));
 }
}
void continuousFeedCombinations(){
 REQUIRE(aa12.pellets.value==12&&aa12.spreadHorizontal.value==5);   // pellet balance; spread unchanged
 REQUIRE(near(rem870.falloff.end.value,feet(80).value)&&near(rem870.falloff.minimum.value,.5));   // 0.99.6 sheet
 for(auto action:{ActionType::Automatic,ActionType::Pump})for(auto type:{ReloadType::ShellByShell,ReloadType::DetachableMagazine}){
  auto spec=rem870;spec.action=action;spec.reload=type;
  REQUIRE(automaticAction(&spec)==(action==ActionType::Automatic));
  REQUIRE(shellLoading(&spec)==(type==ReloadType::ShellByShell));
  REQUIRE(pumpAction(&spec)==(action==ActionType::Pump));
  for(auto view:{View::FirstPerson,View::ThirdPerson})for(int initial:{0,1,6})for(int stock:{7,20}){
   auto ctx=first;ctx.view=view;ReloadState reload;PumpState pump;FeedProof proof;int loaded=initial;
   REQUIRE(reload.start(ctx,type,loaded,7,stock));REQUIRE(!fireAllowed(ctx,reload,pump));
   if(type==ReloadType::DetachableMagazine)REQUIRE(reload.completeMagazine(reload.token(),ctx,loaded,7,stock));
   else{
    const std::string v=view==View::FirstPerson?"fp":"tp";
    // A low-FPS burst can arrive out of order. Duplicates and inactive-view
    // events must not grant extra shells or lose a later insertion.
    for(unsigned n=7;n>0;--n)for(bool insert:{false,true}){
     auto e=parseFeedEvent(std::string(insert?"hazefeedinsert_":"hazefeedend_")+v+"_"+std::to_string(n));
     REQUIRE(e&&e->ordinal==n&&e->insert==insert);
     auto wrong=*e;wrong.view=view==View::FirstPerson?View::ThirdPerson:View::FirstPerson;
     REQUIRE(!proof.record(wrong,view));REQUIRE(proof.record(*e,view));REQUIRE(!proof.record(*e,view));
    }
    for(unsigned n=1;loaded<7;++n){
     auto t=reload.beginInsertion(ctx,loaded,7,stock);REQUIRE(t.cycle==n);
     REQUIRE(proof.inserted(n)&&proof.ended(n));REQUIRE(reload.insert(t,ctx,loaded,7,stock));
     REQUIRE(!reload.insert(t,ctx,loaded,7,stock));REQUIRE(reload.finishInsertion(t,ctx));
    }
    REQUIRE(reload.finish(reload.token(),ctx));proof.clear();
    for(unsigned n=1;n<=7;++n)REQUIRE(!proof.inserted(n)&&!proof.ended(n));
   }
   REQUIRE(loaded==7);pump.restore(action,pumpAction(&spec),ctx);
   REQUIRE(fireAllowed(ctx,reload,pump)==(action==ActionType::Automatic));
   if(action==ActionType::Pump)REQUIRE(pump.complete(pump.begin(ctx),ctx));
   REQUIRE(fireAllowed(ctx,reload,pump));
  }
 }
 for(auto tag:{"hazefeedinsert_fp_0","hazefeedend_tp_17","hazefeedend_fp_1x","hazefeedinsert_xp_1","hazefeedend_fp_4294967296"})REQUIRE(!parseFeedEvent(tag));
 ReloadState reload;FeedProof proof;int loaded=0;
 REQUIRE(reload.start(first,ReloadType::ShellByShell,0,7,3));auto t=reload.beginInsertion(first,0,7,3);
 REQUIRE(proof.record({View::FirstPerson,1,false},first.view));
 REQUIRE(!proof.inserted(1)&&!reload.finishInsertion(t,first));
 REQUIRE(reload.insert(t,first,loaded,7,3)&&loaded==1);
 reload.cancel();proof.clear();REQUIRE(loaded==1&&!reload.insert(t,first,loaded,7,3));
}

void pumpToFeedTransition(){
 for(bool eligible:{false,true})for(bool held:{false,true})for(bool busy:{false,true})for(bool need:{false,true}){
  REQUIRE(pumpHeldAim(true,eligible,held,1,busy,false,need)==(eligible&&held&&!busy&&!need));
  REQUIRE(!pumpHeldAim(false,eligible,held,1,busy,false,need));
  REQUIRE(!pumpHeldAim(true,eligible,held,0,busy,false,need));
  REQUIRE(!pumpHeldAim(true,eligible,held,1,busy,true,need));
 }
 // Play the real policies through interrupted cycle -> feed -> new cycle.
 // Neither the stale completion nor loading a shell may satisfy the pump.
 for(auto view:{View::FirstPerson,View::ThirdPerson})for(int capacity:{5,7})for(int initial=0;initial<capacity;++initial){
  auto ctx=first;ctx.view=view;const int total=capacity+10;
  ufg::Magazine m;m.capacity=capacity;m.loaded=initial;m.needsCycle=true;m.reloading=m.cycling=true;
  PumpState pump;pump.restore(ActionType::Pump,true,ctx);auto old=pump.begin(ctx);
  REQUIRE(canFeedAfterPump(&rem870,m.reloading,m.cycling,false,false,m.loaded,m.capacity,total));
  REQUIRE(!canFeedAfterPump(&aa12,true,true,false,false,m.loaded,m.capacity,total));
  REQUIRE(!canFeedAfterPump(&rem870,true,true,false,false,capacity,capacity,total));
  REQUIRE(!canFeedAfterPump(&rem870,true,true,false,false,initial,capacity,initial));
  REQUIRE(!canFeedAfterPump(&rem870,true,true,true,false,initial,capacity,total));
  m.cancel();pump.cancel();m.cycleBlocked=false;
  REQUIRE(m.loaded==initial&&m.needsCycle&&pump.required()&&!pump.complete(old,ctx));
  FeedExit exit;exit.begin(ctx);REQUIRE(!exit.advance(ctx,.1));REQUIRE(!exit.advance(ctx,.1));REQUIRE(exit.advance(ctx,.05));exit.clear();
  ReloadState feed;REQUIRE(feed.start(ctx,ReloadType::ShellByShell,m.loaded,capacity,total));m.reloading=true;
  auto shell=feed.beginInsertion(ctx,m.loaded,capacity,total);
  REQUIRE(feed.insert(shell,ctx,m.loaded,capacity,total));REQUIRE(m.loaded==initial+1);
  REQUIRE(!feed.insert(shell,ctx,m.loaded,capacity,total));REQUIRE(!pump.complete(old,ctx));
  feed.cancel();m.cancel();m.cycleBlocked=false;
  REQUIRE(m.needsCycle&&!fireAllowed(ctx,feed,pump));
  auto next=pump.begin(ctx);REQUIRE(next.generation!=old.generation&&!pump.complete(old,ctx));
  REQUIRE(pump.complete(next,ctx)&&fireAllowed(ctx,feed,pump));
  REQUIRE(m.loaded==initial+1);
  // A view/weapon/session change cannot complete the new pump either.
  pump.restore(ActionType::Pump,true,ctx);next=pump.begin(ctx);auto wrong=ctx;++wrong.session;
  REQUIRE(!pump.complete(next,wrong));pump.cancel();REQUIRE(pump.required());
 }
}

