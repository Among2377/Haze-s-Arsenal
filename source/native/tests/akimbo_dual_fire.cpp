#include "../src/AkimboFirePolicy.h"
#include "../src/Magazine.h"
#include "../src/ShotTransaction.h"
#include "../src/ShotAccounting.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <type_traits>
using namespace hazeAkimbo;
static unsigned checks=0;
static void check(bool value,const char* label){++checks;if(!value){std::printf("FAILED %s\n",label);std::exit(1);}}
static PreparationContext context(int view=9){return {21,7,3,101,0xFE001031,42,view,false};}
struct Guns {
 std::array<ufg::Magazine,2> bank;ufg::Magazine mag;Hand active=Hand::right;
 ufg::ShotTransaction tx;int inventory=30,inFlight=0,launches=0,maxInFlight=0,visualReleases=0;Playback playback;
 std::array<unsigned,2> shots{};std::array<std::uint32_t,2> tokens{};
 Guns(int right=7,int left=7,int stock=30):inventory(stock){
  clampReservations(right,left,stock);for(auto& m:bank)m.capacity=7;bank[0].loaded=right;bank[1].loaded=left;mag=bank[0];
 }
 ufg::Magazine& other(){return bank[static_cast<unsigned>(hazeAkimbo::other(active))];}
 bool select(Hand hand){
  if(mag.pending||mag.reloading)return false;if(hand==active)return true;
  const auto sequence=mag.sequence;bank[static_cast<unsigned>(active)]=mag;active=hand;mag=bank[static_cast<unsigned>(active)];mag.sequence=std::max(sequence,mag.sequence);return true;
 }
 std::uint32_t begin(Hand hand){
  check(select(hand),"select only after previous receipt");
  const auto token=mag.request(available(inventory,other().loaded),.2);if(!token)return 0;
  tx.publish({token,0xFE001031,0xFE002804,21,true,mag.loaded-1,false,hand==Hand::left});
  check(mag.authorize(token),"per-cartridge native authorization");tx.markClaimed(token);
  ++inFlight;maxInFlight=std::max(maxInFlight,inFlight);tokens[static_cast<unsigned>(hand)]=token;
  const auto published=tx.read();check(published.claimed&&published.left==(hand==Hand::left)&&published.loadedAfter==mag.loaded,"transaction owns exact hand and remaining rounds");
  return token;
 }
 void finish(std::uint32_t token,Burst& burst,bool expectedActive=true){
  ufg::ShotReceipt receipt;receipt.begin(token,0xFE001031,0xFE002804);receipt.observe(0xFE001031,0xFE002804);
  check(receipt.confirmed(token),"one actual projectile receipt");
  ++launches;--inventory;++shots[static_cast<unsigned>(active)];
  check(mag.finish(token,1),"exactly one inventory cartridge consumed");tx.retire(token);--inFlight;
  const bool confirmed=burst.confirm(active);
  check(confirmed==expectedActive,expectedActive?"burst confirms attempted hand once":"late canceled receipt cannot restore burst confirmation");
 }
 void visual(Burst& burst){
  // The only remaining Native release is at the end of the active group pump.
  if(!burst.active||mag.pending||burst.pending)return;
  const auto confirmed=burst.confirmed;burst.clear();
  if(confirmed){playback.shot(confirmed);++visualReleases;}
 }
 void drain(Burst& burst){
  for(unsigned step=0;step<2&&!mag.pending;++step){auto hand=burst.take(mag.pending!=0);if(!hand)break;const auto token=begin(*hand);if(token)finish(token,burst);}
 }
};
int main(){
 static_assert(std::is_trivially_copyable_v<Burst>&&std::is_trivially_copyable_v<FirePreparation>&&std::is_trivially_copyable_v<Playback>);
 check(fireAction(1)==1&&fireAction(2)==2&&fireAction(3)==5&&fireAction(0)==0,"GLOB 0/1/2/5 fire contract");
 {
  Presses edges;edges.press(Hand::right);edges.press(Hand::left);
  check(takePresses(edges,true,true)==3,"same input batch takes both presses together");
  check(takePresses(edges,true,true)==0,"held buttons do not repeat");
  edges.press(Hand::right);edges.press(Hand::left);check(takePresses(edges,false,true)==2&&takePresses(edges,true,true)==1,"cooling hand waits independently");
  edges.press(Hand::right);edges.advance(.126);check(!takePresses(edges,true,true),"old gesture remains bounded");
 }
 {
  FirePreparation prep;const auto owner=context();prep.begin(owner,3,3);
  check(prep.active&&prep.requested==3&&prep.visual==3,"one group prepares both live hands");
  check(!prep.ack(*readyEvent("hazeakimboreadyr"),owner)&&!prep.ack(*readyEvent("hazeakimboreadyl"),owner),"one hand readiness cannot approve pair");
  check(!prep.ack(*readyEvent("hazeakimboreadyfpb"),owner),"inactive first-person graph cannot approve third-person pair");
  check(prep.ack(*readyEvent("hazeakimboreadyb"),owner),"real Both readiness approves exactly one group");
  check(!prep.ack(*readyEvent("hazeakimboreadyb"),owner),"duplicate Both readiness not replayed");
  check(prep.advance(.016,owner,true)==Preparation::Progress::acknowledged,"native update receives paired ready proof");
  Burst burst;burst.begin(owner,prep.requested,prep.visual);Guns guns;guns.drain(burst);
  check(guns.launches==2&&guns.shots[0]==1&&guns.shots[1]==1&&guns.inventory==28,"one update drains two real cartridges");
  check(guns.maxInFlight==1&&!guns.mag.pending&&guns.tx.read().token==0,"never two simultaneous engine transactions");
  check(guns.tokens[1]>guns.tokens[0],"right and left never reuse shot tokens");
  check(burst.confirmed==3&&!burst.pending&&!burst.take(false),"bounded pair cannot create third cartridge");
  check(!burst.confirm(Hand::right),"receipt duplication never repeats a hand");
  check(guns.mag.request(available(guns.inventory,guns.other().loaded),.2)==0,"last fired left retains own cooldown");
  guns.select(Hand::right);check(guns.mag.request(available(guns.inventory,guns.other().loaded),.2)==0,"switching back never resets right cooldown");
 }
 {
  const auto owner=context();Burst burst;burst.begin(owner,3,3);Guns guns;
  const auto first=burst.take(guns.mag.pending!=0);check(first==Hand::right,"native pair drains in deterministic order");
  const auto token=guns.begin(*first);
  check(!burst.take(guns.mag.pending!=0)&&!guns.select(Hand::left),"VM fallback waits for existing pending receipt");
  guns.finish(token,burst);const auto second=burst.take(guns.mag.pending!=0);check(second==Hand::left,"second gesture resumes only after first receipt");
  const auto left=guns.begin(*second);guns.finish(left,burst);
  check(guns.launches==2&&guns.maxInFlight==1&&burst.confirmed==3,"fallback serializes pair without parallel authorization");
 }
 {
  Playback display;display.shot(1);display.advance(.05);
  check(display.mask()==1,"first hand still in .2 second recoil");
  FirePreparation prep;const auto owner=context();prep.begin(owner,2,display.mask()|2);
  check(prep.requested==2&&prep.visual==3,"second-hand input selects Both pose without requesting first-hand cartridge again");
  prep.window(owner);check(prep.takeRetry()&&!prep.takeRetry(),"one real AttackWinStart permits one graph reentry request");
  prep.window(owner);check(prep.takeRetry(),"real Ready/attackStop permits bounded second reentry");
  prep.window(owner);check(!prep.takeRetry(),"graph retries cannot run each frame");
  check(prep.ack(*readyEvent("hazeakimboreadyb"),owner),"overlapping action waits for actual Both pose ready");
  Burst burst;burst.begin(owner,prep.requested,prep.visual);Guns guns;guns.drain(burst);
  check(guns.shots[0]==0&&guns.shots[1]==1&&burst.confirmed==2,"visual union never refires earlier right cartridge");
  display.shot(burst.confirmed);check(display.mask()==3&&fireAction(display.mask())==5,"two recoil displays can overlap");
  display.advance(.151);check(display.mask()==2,"earlier right recoil expires independently");
  display.advance(.05);check(display.mask()==0,"both visual tails terminate");
 }
 {
  FirePreparation prep;auto owner=context(0);prep.begin(owner,3,3);
  check(!prep.ack(*readyEvent("hazeakimboreadyb"),owner),"third-person tag cannot approve first-person group");
  check(prep.ack(*readyEvent("hazeakimboreadyfpb"),owner),"first-person Both ready is view-specific");
  prep.clear();prep.begin(owner,1,1);check(prep.ack(*readyEvent("hazeakimboreadyfpr"),owner),"first-person right ready path");
  prep.clear();prep.begin(owner,2,2);check(prep.ack(*readyEvent("hazeakimboreadyfpl"),owner),"first-person left ready path");
  check(!readyEvent("bowdrawn")&&!readyEvent("arrowrelease"),"generic graph outputs do not approve cartridges");
 }
 {
  const auto owner=context();FirePreparation prep;prep.begin(owner,3,3);auto changed=owner;changed.instance++;
  check(!prep.ack(*readyEvent("hazeakimboreadyb"),changed),"instance swap rejects queued Both ready");
  changed=owner;changed.view=0;check(prep.advance(.016,changed,true)==Preparation::Progress::invalid,"camera switch cancels pair preparation");
  check(prep.advance(.351,owner,true)==Preparation::Progress::expired,"missing Both annotation never fires on time alone");
  Burst burst;burst.begin(owner,3,3);Guns guns;auto first=burst.take(false);auto token=guns.begin(*first);
  changed=owner;changed.equipRevision++;check(!burst.matches(changed),"equip boundary fences unattempted second cartridge");
  burst.clear();check(!burst.take(false),"cancel discards second hand gesture");
  // Cancellation owns the new fall/dodge/reload pose. The old callback still
  // settles its one real cartridge, but it has no live visual group to release.
  guns.playback.clear();guns.finish(token,burst,false);guns.visual(burst);
  check(guns.inventory==29&&guns.launches==1&&guns.mag.shots==1&&!guns.mag.pending&&guns.tx.read().token==0,"late canceled callback still settles exactly one authorized cartridge");
  check(!burst.active&&burst.confirmed==0&&guns.visualReleases==0&&guns.playback.mask()==0,"late receipt cannot reactivate release or override canceled pose");
  guns.visual(burst);check(guns.visualReleases==0,"a later pump cannot replay canceled visual completion");
  check(guns.tokens[1]==0,"cancel does not schedule leftover left shot");
 }
 {
  Burst burst;burst.begin(context(),3,3);Guns limited(7,7,10);limited.drain(burst);
  check(limited.inventory==8&&limited.mag.loaded==2&&limited.other().loaded==6,"paired stock reservation remains backed after two cartridges");
  check(limited.mag.loaded+limited.other().loaded<=limited.inventory,"neither hand borrows other hand reservation");
 }
 {
  const ReloadContext fp{21,7,3,0xFE001031,42,0,false};ReloadProof proof;proof.begin(fp,Hand::right,true);
  check(proof.active,"new explicit first-person reload proof enabled only on request");
  check(reloadEvent("hazeakimboreloaddonefpr")==ReloadEvent::doneFirstRight&&reloadEvent("hazeakimboreloaddonefpl")==ReloadEvent::doneFirstLeft,"first-person completion names match payload contract");
  check(!proof.record(ReloadEvent::doneRight,fp,true,false,true),"inactive third-person done cannot complete first-person reload");
  check(!proof.record(ReloadEvent::engineStop,fp,true,false,true),"first-person early graph stop never grants ammo");
  check(!proof.record(ReloadEvent::doneFirstLeft,fp,true,false,true),"wrong first-person hand done rejected");
  check(proof.record(ReloadEvent::attach,fp,true,false,true)&&proof.record(ReloadEvent::doneFirstRight,fp,true,false,true),"first-person own attachment and done accepted");
  ufg::Magazine mag;mag.capacity=7;mag.startReload(20,2.666667-.12);mag.attached=proof.attached;mag.ended=proof.done;mag.advance(2.366667);
  check(!mag.complete(20)&&mag.loaded==0,"first-person proof still requires common minimum time");mag.advance(.181);check(mag.complete(20)&&mag.loaded==7,"first-person completion fills once after proven action and time");
 }
 {
  Burst live;live.begin(context(),3,3);Guns guns;guns.drain(live);guns.visual(live);
  check(guns.launches==2&&guns.visualReleases==1&&guns.playback.mask()==3,"uncanceled pair still publishes one Both visual after both receipts");
  guns.visual(live);check(guns.visualReleases==1,"normal completed group visual cannot repeat");
 }

 std::printf("akimbo dual fire: %u checks passed\n",checks);
}
