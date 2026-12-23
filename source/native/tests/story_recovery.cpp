#include "StoryPolicy.h"
#include "../../shared/MainThreadPolicy.h"
#include "../../shared/SessionPolicy.h"
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <source_location>

namespace {
unsigned checks=0;
void check(bool condition,std::source_location where=std::source_location::current()){
 ++checks;
 if(!condition){std::cerr<<"story recovery FAILED line "<<where.line()<<'\n';std::exit(1);}
}
bool same(const hazeStory::State& a,const hazeStory::State& b){
 return a.initialized==b.initialized&&a.spawn==b.spawn&&a.intro==b.intro&&a.silver==b.silver&&
        a.stage==b.stage&&a.migrated==b.migrated&&a.giftClaimed==b.giftClaimed;
}
}

int main(){
 using namespace hazeStory;
 // Existing valid v1/v2 records retain their complete state and v1 gift policy.
 LegacyState v1{1,1,0,1,20,0};
 auto one=decode(1,&v1,sizeof(v1));
 check(one.has_value());check(same(*one,State{1,1,0,1,20,0,0}));
 LegacyState oldCompleted{1,1,1,1,100,1};
 auto migrated=decode(1,&oldCompleted,sizeof(oldCompleted));
 check(migrated.has_value());check(same(*migrated,State{1,1,1,1,100,1,1}));
 const State active{1,1,0,1,20,0,1};
 auto two=decode(2,&active,sizeof(active));
 check(two.has_value());check(same(*two,active));
 SavedStateV3 v3{active};
 auto three=decode(3,&v3,sizeof(v3));
 check(three.has_value());check(same(*three,active));

 // v3 can explicitly say that Story has not yet initialized. Older formats
 // cannot make an all-zero payload pass as a valid initialized HAST record.
 SavedStateV3 beforeStartup{};
 auto explicitEmpty=decode(3,&beforeStartup,sizeof(beforeStartup));
 check(explicitEmpty.has_value());check(empty(*explicitEmpty));
 State zero{};LegacyState oldZero{};
 check(!decode(1,&oldZero,sizeof(oldZero)));check(!decode(2,&zero,sizeof(zero)));
 check(!decode(3,nullptr,sizeof(v3)));
 for(unsigned version:{0u,4u,0xFFFFFFFFu})check(!decode(version,&v3,sizeof(v3)));
 for(unsigned length:{0u,1u,23u,24u,27u,28u,31u,33u})check(!decode(3,&v3,length));
 check(!decode(1,&v1,sizeof(v1)-1));check(!decode(2,&active,sizeof(active)+1));
 auto invalidPresence=v3;invalidPresence.presence=0;
 check(!decode(3,&invalidPresence,sizeof(invalidPresence)));
 invalidPresence.presence=2;check(!decode(3,&invalidPresence,sizeof(invalidPresence)));
 for(unsigned field=0;field<7;++field){
  State bad=active;
  switch(field){case 0:bad.initialized=0;break;case 1:bad.spawn=2;break;
   case 2:bad.intro=2;break;case 3:bad.silver=2;break;case 4:bad.stage=99;break;
   case 5:bad.migrated=2;break;case 6:bad.giftClaimed=2;break;}
  check(!decode(2,&bad,sizeof(bad)));
  SavedStateV3 bad3{bad};check(!decode(3,&bad3,sizeof(bad3)));
 }

 // A valid co-save is authoritative even when engine remnants disagree.
 EngineProgress contradictory{true,true,true,false,100};
 auto stored=recover(active,true,contradictory);
 check(stored.reason==Recovery::stored);check(same(stored.story,active));
 auto legacyKept=recover(*migrated,true,{});
 check(legacyKept.reason==Recovery::stored);check(legacyKept.story.migrated==1);
 check(legacyKept.story.stage==100&&legacyKept.story.giftClaimed==1);
 evaluate(legacyKept.story,2,0,false,10);
 check(legacyKept.story.intro==1&&legacyKept.story.stage==100);
 check(!reserveGift(legacyKept.story,true));

 // Missing/corrupt HAST cannot erase explicit engine completion evidence.
 for(unsigned evidence=0;evidence<3;++evidence){
  EngineProgress e{};e.silver=true;
  if(evidence==0)e.completed=true;
  if(evidence==1)e.introDone=true;
  if(evidence==2)e.stage=100;
  auto finished=recover({},false,e);
  check(finished.reason==Recovery::engineCompleted);
  check(same(finished.story,State{1,1,1,1,100,0,1}));
  check(!giftEligible(finished.story));check(!reserveGift(finished.story,true));
 }
 for(unsigned stage:{10u,20u}){
  EngineProgress e{};e.stage=stage;
  auto resumed=recover({},false,e);
  check(resumed.reason==Recovery::engineInProgress);
  check(resumed.story.stage==stage&&resumed.story.spawn==1);
  check(resumed.story.migrated==0&&resumed.story.intro==0);
  check(resumed.story.giftClaimed==1);check(!reserveGift(resumed.story,true));
 }
 EngineProgress spawned{};spawned.spawned=true;
 auto spawnedOnly=recover({},false,spawned);
 check(spawnedOnly.reason==Recovery::engineInProgress);
 check(spawnedOnly.story.stage==10&&spawnedOnly.story.giftClaimed==1);

 // Actual affected saves contain 44 gun records but no Story receipt. Gun
 // count is intentionally absent from the recovery interface and irrelevant
 // to completion: a fresh level-2 introduction must remain available.
 const unsigned contextGunRecords=44;
 check(contextGunRecords==44);
 auto fresh=recover({},false,{});
 check(fresh.reason==Recovery::unstarted);
 check(same(fresh.story,State{1,0,0,0,0,0,0}));
 for(unsigned level:{0u,1u}){
  auto waiting=fresh.story;evaluate(waiting,level,0,false,10);
  check(waiting.initialized==1&&waiting.spawn==0&&waiting.stage==0);
  check(waiting.migrated==0&&waiting.giftClaimed==0);
 }
 evaluate(fresh.story,2,0,false,10);
 check(fresh.story.spawn==1&&fresh.story.stage==10);
 check(fresh.story.migrated==0&&fresh.story.giftClaimed==0);
 evaluate(fresh.story,2,0,true,10);
 check(fresh.story.stage==20&&giftEligible(fresh.story));
 check(!reserveGift(fresh.story,false));check(fresh.story.giftClaimed==0);
 check(reserveGift(fresh.story,true));check(!reserveGift(fresh.story,true));
 check(complete(fresh.story));check(!complete(fresh.story));
 check(fresh.story.intro==1&&fresh.story.stage==100&&fresh.story.migrated==0);

 // Saving before session initialization writes an explicit empty v3 receipt;
 // decoding it on the next load must still bootstrap at character level 2.
 SavedStateV3 emptySave{};
 auto emptyLoaded=decode(3,&emptySave,sizeof(emptySave));
 check(emptyLoaded.has_value());
 auto bootstrap=recover(*emptyLoaded,true,{});
 check(bootstrap.reason==Recovery::unstarted);
 evaluate(bootstrap.story,2,0,false,10);
 check(bootstrap.story.stage==10&&bootstrap.story.migrated==0);
 check(bootstrap.story.giftClaimed==0);

 // Regression for off-main DataLoaded: its delivery thread is never owner.
 // Only the engine main thread can consume the startup intent and recover
 // Story. This exercises the actual identity/retry policies together.
 hazeThread::MainThreadIdentity owner;
 constexpr unsigned callbackThread=41608,engineMain=41760;
 hazeSession::StartupRetry startup;
 startup.request(1,false,0);
 check(!owner.accepts(callbackThread,engineMain));
 check(!owner.observePlayerUpdate(callbackThread,engineMain));
 check(startup.pending&&startup.attempts==0);
 check(owner.observePlayerUpdate(engineMain,engineMain));
 check(owner.accepts(engineMain,engineMain));
 check(startup.poll(1,0)==hazeSession::StartupRetry::Poll::attempt);
 auto recoveredOnMain=recover({},false,{});
 evaluate(recoveredOnMain.story,2,0,false,10);
 check(startup.complete(1));check(!startup.pending);
 check(recoveredOnMain.story.stage==10&&recoveredOnMain.story.migrated==0);
 check(startup.poll(1,1)==hazeSession::StartupRetry::Poll::idle);
 std::cout<<"story recovery: "<<checks<<" checks passed\n";
}
