#include "../src/SupplyPolicy.h"
#include <cassert>
#include <cstring>
#include <iostream>
#include <sstream>
using namespace hazeSupply;
constexpr unsigned bit(unsigned k){return 1u<<k;}
// Courier hand-over and a letter choice, as the bridge performs them.
bool deliverAndClaim(State& s,unsigned kind,float day){
 const auto id=s.slots[kind].id;
 if(!markDispatched(s,kind,id))return false;
 if(!markDelivered(s,kind))return false;
 return claim(s,kind,id,day);
}
void milestoneEvents(){
 State s;start(s);
 assert(evaluate(s,19,1,7)==0);
 assert(evaluate(s,20,2,7)==bit(0));                 // 19 -> 20
 assert(evaluate(s,20,2,7)==0&&evaluate(s,25,3,7)==0); // repeated checks never duplicate
 assert(deliverAndClaim(s,0,2));
 assert(evaluate(s,41,4,7)==bit(1));                 // 39 -> 41 still creates level 40
 State jump;start(jump);
 assert(evaluate(jump,61,1,7)==(bit(0)|bit(1)|bit(2))); // each passed milestone exactly once
 assert(jump.slots[0].id!=jump.slots[1].id&&jump.slots[1].id!=jump.slots[2].id);
 assert(evaluate(jump,61,9,7)==0);
 // Claimed milestones never return.
 State done;start(done);evaluate(done,20,1,7);assert(deliverAndClaim(done,0,1));
 for(int level=20;level<=200;level+=5)assert(!(evaluate(done,level,1,7)&bit(0)));
}
void regularTimer(){
 State s;start(s);
 evaluate(s,20,10,7);
 assert(evaluate(s,20,30,7)==0);                     // no regular before the first claim
 assert(deliverAndClaim(s,0,10));
 assert(evaluate(s,20,16.99f,7)==0);
 assert(evaluate(s,20,17,7)==bit(regularKind));      // 7 days after the level-20 claim
 // Unclaimed regular never stacks while time keeps passing.
 for(float d=18;d<60;d+=1)assert(!(evaluate(s,20,d,7)&bit(regularKind)));
 assert(deliverAndClaim(s,regularKind,60));
 assert(evaluate(s,20,66.9f,7)==0&&evaluate(s,20,67,7)==bit(regularKind));
 // Level below 20 never receives a regular event even if the cycle started.
 State low;start(low);low.regularStarted=1;low.lastClaimDay=0;assert(evaluate(low,19,100,7)==0);
}
void exampleA(){
 State s;start(s);
 evaluate(s,20,10,7);assert(deliverAndClaim(s,0,10));
 assert(evaluate(s,20,17,7)==bit(regularKind));assert(deliverAndClaim(s,regularKind,17));
 assert(evaluate(s,40,18,7)==bit(1));assert(deliverAndClaim(s,1,18));
 assert(dueDay(s,7)==25);
 assert(evaluate(s,40,24.9f,7)==0&&evaluate(s,40,25,7)==bit(regularKind));
}
void exampleB(){
 State s;start(s);
 evaluate(s,20,10,7);assert(deliverAndClaim(s,0,10));
 evaluate(s,40,15,7);assert(deliverAndClaim(s,1,15));   // level 40 on day 15 resets the cycle
 assert(evaluate(s,40,17,7)==0);                        // old day-17 schedule discarded
 assert(evaluate(s,40,21.9f,7)==0&&evaluate(s,40,22,7)==bit(regularKind));
}
void exampleC(){
 State s;start(s);
 evaluate(s,20,10,7);assert(deliverAndClaim(s,0,10));
 assert(evaluate(s,20,17,7)==bit(regularKind));
 const auto regularId=s.slots[regularKind].id;
 assert(markDispatched(s,regularKind,regularId)&&markDelivered(s,regularKind)); // delivered, unread
 assert(evaluate(s,40,18,7)==bit(1));                   // level 40 next day: both kept
 assert(claimable(s,regularKind));
 const auto levelId=s.slots[1].id;assert(markDispatched(s,1,levelId));
 assert(claim(s,1,levelId,19));assert(s.lastClaimDay==19);
 assert(!claim(s,1,levelId,19));                        // same choice twice: ignored
 assert(claim(s,regularKind,regularId,20));             // other event still independent
 assert(!claim(s,regularKind,regularId,20));
 assert(dueDay(s,7)==27&&evaluate(s,40,26,7)==0&&evaluate(s,40,27,7)==bit(regularKind));
 assert(s.slots[regularKind].id!=regularId);            // a new regular event has a new identity
}
void claimsAndLetters(){
 State s;start(s);evaluate(s,20,1,7);
 const auto id=s.slots[0].id;
 assert(!claimable(s,0)&&!claim(s,0,id,1));             // not before the courier was asked
 assert(markDispatched(s,0,id)&&!markDispatched(s,0,id)); // one courier request per event
 assert(claimable(s,0));                                // milestone letter is unique proof
 assert(!claim(s,0,id+1,1));                            // stale/foreign event ID
 // "Later": nothing changes, the menu can be reopened.
 assert(claimable(s,0)&&s.slots[0].stage==dispatched);
 assert(claim(s,0,id,1)&&!claimable(s,0)&&(s.claimed&bit(0)));
 // Regular letters share one base form: an old copy does not open the new event.
 s.lastClaimDay=0;evaluate(s,20,7,7);
 const auto rid=s.slots[regularKind].id;
 assert(markDispatched(s,regularKind,rid,2)&&!claimable(s,regularKind));
 assert(!deliverySourceValid(0x123,0x39FB9)&&!claimable(s,regularKind)); // old letter moved from a chest
 assert(!deliverySourceValid(0,0)&&!deliverySourceValid(0x39FB9,0));     // missing VM property fails closed
 assert(deliverySourceValid(0x39FB9,0x39FB9)&&markDelivered(s,regularKind)&&claimable(s,regularKind));
 assert(offerResponseValid(7,21,7,21));
 assert(!offerResponseValid(6,21,7,22)&&!offerResponseValid(7,21,7,22)&&!offerResponseValid(7,0,7,0));
 State failed;start(failed);evaluate(failed,20,1,7);const auto fid=failed.slots[0].id;
 assert(markDispatched(failed,0,fid)&&blockClaim(failed,0,fid)&&valid(failed));
 assert(!claimable(failed,0)&&!claim(failed,0,fid,1)&&!resendable(failed,0));
 auto restored=failed;assert(valid(restored)&&!claimable(restored,0)); // persisted transaction lock
 restored.slots[0].pad[0]=2;assert(!valid(restored));
 assert(resendable(s,regularKind)==false);
 State r;start(r);evaluate(r,20,1,7);const auto rid0=r.slots[0].id;markDispatched(r,0,rid0);assert(resendable(r,0));
 assert(requeue(r,0)&&r.slots[0].stage==pending&&r.slots[0].id==rid0&&!requeue(r,0)); // same event, sent again
 assert(markDispatched(r,0,rid0)&&markDelivered(r,0)&&!requeue(r,0));               // delivered: never resent
 assert(kindOfLetter(0x03002A00)==0&&kindOfLetter(0xFE002A05)==5&&kindOfLetter(0x03002A07)==kinds&&kindOfLetter(0x03002800)==kinds);
}
// Level 20: two texts, one event (MQ104 stage 160 decides the text at hand-over).
void dragonbornBranch(){
 assert(kindOfLetter(0x03002A06)==0&&kindOfLetter(0x03002A00)==0);   // both texts read as the level-20 event
 assert(variantFor(false)==common&&variantFor(true)==dragonborn);
 // A: not Dragonborn (or dragon killed but Balgruuf not told: stage 160 not done).
 State a;start(a);assert(evaluate(a,20,1,7)==bit(0));
 const auto ida=a.slots[0].id;assert(markDispatched(a,0,ida,0,variantFor(false))&&a.slots[0].variant==common);
 assert(markDelivered(a,0,variantFor(false))&&a.slots[0].variant==common&&claim(a,0,ida,2));
 // B: Dragonborn before level 20.
 State b;start(b);evaluate(b,20,1,7);const auto idb=b.slots[0].id;
 assert(markDispatched(b,0,idb,0,dragonborn)&&markDelivered(b,0,dragonborn)&&b.slots[0].variant==dragonborn);
 // C: sent as common, MQ104 finished before the courier arrived -> Dragonborn text at hand-over.
 State c;start(c);evaluate(c,20,1,7);const auto idc=c.slots[0].id;
 assert(markDispatched(c,0,idc,0,common)&&markDelivered(c,0,dragonborn)&&c.slots[0].variant==dragonborn);
 // Hand-over is final: a later MQ104 change cannot switch or re-deliver the text.
 assert(!markDelivered(c,0,common)&&c.slots[0].variant==dragonborn);
 // Only one level-20 event, whichever text; one claim, one timer reset.
 assert(evaluate(c,20,2,7)==0&&claim(c,0,idc,3)&&!claim(c,0,idc,3)&&c.claims==1&&c.lastClaimDay==3);
 // D: claimed with the common text, Dragonborn afterwards: nothing new, ever.
 for(float d=3;d<9.9f;d+=1)assert(!(evaluate(a,20,d,7)&bit(0)));
 assert(a.slots[0].stage==empty&&(a.claimed&bit(0)));
 // Other kinds never carry a variant; a saved one is rejected.
 State v;start(v);evaluate(v,41,1,7);assert(markDispatched(v,1,v.slots[1].id,0,dragonborn)&&v.slots[1].variant==unset);
 State bad=v;bad.slots[1].variant=dragonborn;assert(!valid(bad));
 bad=v;bad.slots[0].variant=3;assert(!valid(bad));
 assert(valid(c)&&valid(a));
}
void amounts(){
 assert(rounds(20)==100&&rounds(39)==100&&rounds(40)==125&&rounds(59)==125&&rounds(60)==150);
 assert(rounds(65)==150&&rounds(79)==150&&rounds(80)==175&&rounds(99)==175&&rounds(100)==200&&rounds(250)==200);
 assert(wholeLevel(19.99f)==19&&wholeLevel(20.f)==20&&wholeLevel(-1)==0&&wholeLevel(std::nanf(""))==0);
}
void settingsAndMigration(){
 int days=7;
 std::istringstream defaults("[Marksmanship]\niSupplyDays=7\n");readInterval(defaults,days);assert(days==7);
 std::istringstream saved("\xEF\xBB\xBF[Other]\niSupplyDays=2\n[Marksmanship]\niSupplyDays = 10 ; user\n");readInterval(saved,days);assert(days==10);
 std::istringstream bad("[Marksmanship]\niSupplyDays=-3\niSupplyDays=abc\niSupplyDays=999\n");readInterval(bad,days);assert(days==30);
 assert(intervalDays(0)==1&&intervalDays(31)==30);
 // MCM 7 -> 10 on day 12 after a day-10 claim: due on day 20, claim day unchanged.
 State s;start(s);evaluate(s,20,10,7);assert(deliverAndClaim(s,0,10));
 assert(evaluate(s,20,12,10)==0&&s.lastClaimDay==10&&dueDay(s,10)==20);
 assert(evaluate(s,20,19.9f,10)==0&&evaluate(s,20,20,10)==bit(regularKind));
 // Shortened past due: exactly one pending regular event.
 State t;start(t);evaluate(t,20,10,30);assert(deliverAndClaim(t,0,10));
 assert(evaluate(t,20,25,1)==bit(regularKind)&&evaluate(t,20,25,1)==0);
 // Existing level-65 save: no backfilled letters, cycle starts today.
 State m;migrate(m,65,40);
 assert(m.generated==(bit(0)|bit(1)|bit(2))&&m.claimed==m.generated&&m.migrated==1&&m.regularStarted==1);
 assert(evaluate(m,65,46,7)==0&&evaluate(m,80,46,7)==bit(3)&&evaluate(m,80,47,7)==bit(regularKind));
 State young;migrate(young,12,40);assert(!young.generated&&!young.regularStarted&&evaluate(young,20,41,7)==bit(0));
}
void persistence(){
 State s;start(s);evaluate(s,41,5,7);markDispatched(s,0,s.slots[0].id);
 assert(valid(s));
 State copy;std::memcpy(&copy,&s,sizeof(s));assert(valid(copy)&&copy.slots[1].id==s.slots[1].id);
 State bad=s;bad.claimed=bit(4);assert(!valid(bad));          // claimed without being generated
 bad=s;bad.slots[2]={99,pending,unset,{},1};assert(!valid(bad));    // slot for a milestone never generated
 bad=s;bad.slots[0].stage=7;assert(!valid(bad));
 bad=s;bad.lastClaimDay=std::nanf("");assert(!valid(bad));
 State empty;assert(!valid(empty));
}
int main(int argc,char** argv){
 const std::string_view mode=argc>1?argv[1]:"all";
 if(mode=="milestones"||mode=="all")milestoneEvents();
 if(mode=="regular"||mode=="all"){regularTimer();exampleA();exampleB();exampleC();}
 if(mode=="claims"||mode=="all"){claimsAndLetters();amounts();}
 if(mode=="dragonborn"||mode=="all")dragonbornBranch();
 if(mode=="settings"||mode=="all"){settingsAndMigration();persistence();}
 std::cout<<"supply "<<mode<<" passed\n";
}
