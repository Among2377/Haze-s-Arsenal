#include "../src/AkimboPolicy.h"
#include "../src/AkimboBridge.h"
#include "../src/AkimboSave.h"
#include <cstring>
#include <thread>
#include "../src/Magazine.h"
#include "../src/ShotSave.h"
#include "../src/ShotTransaction.h"
#include "../src/ModMagazine.h"
#include <array>
#include <cstdio>
#include <cstdlib>
using hazeAkimbo::Hand;
static int checks=0;
static ufg::ShotTransaction handTransaction;static std::uint64_t activeSession=9;
static ufg::ShotSnapshot readHand(){auto tx=handTransaction.read();return ufg::currentTransaction(tx,activeSession)?tx:ufg::ShotSnapshot{};}
static void check(bool value,const char* label){++checks;if(!value){std::printf("FAILED %s\n",label);std::exit(1);}}
struct Pair {
 std::array<ufg::Magazine,2> bank;ufg::Magazine working;Hand active=Hand::right;int inventory=20;
 Pair(){for(auto& m:bank)m.capacity=7;working=bank[0];}
 ufg::Magazine& other(){return bank[static_cast<unsigned>(hazeAkimbo::other(active))];}
 bool select(Hand hand){
  if(working.pending||working.reloading)return false;
  if(active==hand)return true;
  const auto previous=working.sequence;bank[static_cast<unsigned>(active)]=working;active=hand;working=bank[static_cast<unsigned>(active)];working.sequence=std::max(previous,working.sequence);return true;
 }
 bool reload(){
  if(!working.startReload(hazeAkimbo::available(inventory,other().loaded),2.5))return false;
  working.advance(2.6);working.attached=working.ended=true;return working.complete(hazeAkimbo::available(inventory,other().loaded));
 }
 std::uint32_t request(){return working.request(hazeAkimbo::available(inventory,other().loaded),.2);}
 void finish(std::uint32_t token,int consumed=1){check(working.authorize(token),"authorize one hand");inventory-=consumed;working.finish(token,consumed);}
};
// Same pure record gate and actual Magazine methods as Events/ReloadFire.
// This driver advances a real 60 Hz reload clock and never grants on time alone.
struct ReloadPair:Pair {
 hazeAkimbo::ReloadProof proof;
 hazeAkimbo::ReloadContext context{17,100,3,0xFE001031,42,9,false};
 static constexpr double minimum=2.666667-.12;
 explicit ReloadPair(int rounds=120){inventory=rounds;}
 bool begin(Hand hand){
  if(!select(hand)||!working.startReload(hazeAkimbo::available(inventory,other().loaded),minimum))return false;
  ++context.generation;proof.begin(context,hand);return true;
 }
 bool finish(){
  if(!working.complete(hazeAkimbo::available(inventory,other().loaded)))return false;
  proof.clear();return true;
 }
 bool record(hazeAkimbo::ReloadEvent event,hazeAkimbo::ReloadContext delivered,bool player=true,bool pending=false,bool valid=true){
  if(!proof.record(event,delivered,player,pending,valid))return false;
  working.attached=proof.attached;working.ended=proof.done;finish();return true;
 }
 bool record(hazeAkimbo::ReloadEvent event){return record(event,context);}
 void at(double seconds){
  while(working.reloading&&working.elapsed+1e-12<seconds){working.advance(std::min(1./60.,seconds-working.elapsed));finish();}
 }
 void cancel(){proof.clear();working.cancel();++context.generation;}
 void prove(Hand hand){at(2.30);record(hazeAkimbo::ReloadEvent::attach);at(2.366667);record(hand==Hand::right?hazeAkimbo::ReloadEvent::doneRight:hazeAkimbo::ReloadEvent::doneLeft);at(minimum+.000001);}
};
int main(){
 check(hazeAkimbo::weapon(0x1031)&&!hazeAkimbo::weapon(0x1007),"only akimbo product");
 check(hazeAkimbo::action(Hand::right,false)==1&&hazeAkimbo::action(Hand::left,true)==4,"OAR action contract");
 {
  Pair pair;check(pair.reload()&&pair.working.loaded==7,"right refill");
  check(pair.select(Hand::left)&&pair.reload()&&pair.working.loaded==7&&pair.other().loaded==7,"left independent refill");
  check(pair.inventory==20,"reload only reserves rounds");
  const auto left=pair.request();check(left!=0,"left request");
  check(!pair.select(Hand::right),"cannot swap inflight owner");
  pair.finish(left);check(pair.working.loaded==6&&pair.other().loaded==7&&pair.inventory==19,"one left cartridge only");
  check(pair.select(Hand::right),"swap after finish");const auto right=pair.request();
  check(right>left,"tokens globally increase across hand switch");pair.finish(right);
  check(pair.working.loaded==6&&pair.other().loaded==6&&pair.inventory==18,"independent hand fire");
  check(pair.select(Hand::left)&&pair.request()==0,"left keeps own cadence");
  pair.working.advance(.2);check(pair.request()!=0,"per hand 0.2 second cadence");
 }
 {
  Pair pair;pair.inventory=10;check(pair.reload(),"limited right reload");pair.select(Hand::left);
  check(pair.reload()&&pair.working.loaded==3&&pair.other().loaded==7,"left capacity limited by shared reserve");
  check(pair.working.loaded+pair.other().loaded<=pair.inventory,"pair cannot reserve over inventory");
  pair.select(Hand::right);check(pair.request()!=0,"right may fire while left has reserved rounds");
 }
 {
  int right=7,left=7;hazeAkimbo::clampReservations(right,left,5);check(right==5&&left==0,"external inventory loss is clamped without invention");
  check(!hazeAkimbo::nextReload(7,7,7,50),"both full skip");
  check(hazeAkimbo::nextReload(2,3,7,20)==Hand::right,"manual reload right first");
  check(hazeAkimbo::nextReload(7,3,7,20)==Hand::left,"full right skipped");
  check(hazeAkimbo::nextReload(3,7,7,20)==Hand::right,"full left skipped");
  check(hazeAkimbo::nextReload(7,3,7,20,false)==Hand::left,"proved right completion chains left");
  check(!hazeAkimbo::nextReload(7,3,7,10,false),"no stock for second hand");
 }
 {
  hazeAkimbo::Presses presses;presses.press(Hand::left);presses.press(Hand::right);
  check(presses.take(true,true)==Hand::left,"simultaneous input in observed order");
  check(presses.take(true,true)==Hand::right,"second hand preserved for next serialized shot");
  check(!presses.take(true,true),"no held auto fire");
  presses.press(Hand::left);presses.press(Hand::left);check(!presses.take(true,false),"cooling hand waits");
  check(presses.take(true,true)==Hand::left&&!presses.take(true,true),"one pending click per hand");
  presses.press(Hand::right);presses.advance(.36);check(!presses.take(true,true),"old input expires");
  presses.press(Hand::right);presses.clear();check(!presses.take(true,true),"equip menu draw boundary clears clicks");
 }
 {
  Pair pair;pair.reload();pair.select(Hand::left);pair.reload();const auto token=pair.request();
  check(pair.working.authorize(token),"save pending left authorization");
  const auto saved=ufg::savedView(pair.working,ufg::CycleAction::none);
  check(saved.loaded==6&&!saved.pending&&!saved.authorized&&pair.working.pending==token,"saved left is committed once without changing live transaction");
  ufg::Magazine restored;restored.capacity=7;restored.restore(saved.loaded,saved.sequence,saved.shots,saved.fault);
  check(restored.loaded==6&&pair.other().loaded==7,"save and load preserve asymmetric hand rounds");
  check(!hazeMods::resetForChangedParts(pair.working,9),"parts cannot move an authorized left shot");
  pair.working.finish(token,1);check(hazeMods::resetForChangedParts(pair.working,9),"parts apply after left completion");
  hazeMods::resetForChangedParts(pair.other(),9);check(pair.working.loaded==0&&pair.other().loaded==0&&pair.working.capacity==9&&pair.other().capacity==9,"parts capacity and reset both hands");
 }
 {
  Pair pair;pair.reload();const auto token=pair.request();pair.finish(token,0);
  check(pair.working.fault&&!pair.other().fault,"accounting fault belongs to firing hand");
  check(pair.select(Hand::left)&&pair.reload(),"healthy left remains independent");
  check(pair.other().recoverFault()&&pair.other().loaded==0&&pair.working.loaded==7,"fault recovery empties faulted side without changing healthy rounds");
 }
 {
  hazeAkimbo::readShot=readHand;
  handTransaction.publish({1001,0xFE001031,0x2812,9,true,6,false,true});
  check(!hazeAkimbo::leftFor(0xFE001031),"unclaimed left has no launch hand");
  handTransaction.markClaimed(1001);
  check(hazeAkimbo::leftFor(0xFE001031)&&!hazeAkimbo::leftFor(0xFE001007),"left publication bound to claimed transaction weapon");
  activeSession=10;check(!hazeAkimbo::leftFor(0xFE001031),"load session boundary rejects old hand");activeSession=9;
  handTransaction.retire(1001);check(!hazeAkimbo::leftFor(0xFE001031),"completed token cannot supply a new left launch");
  handTransaction.publish({1002,0xFE001031,0x2812,9,true,6,false,false});handTransaction.markClaimed(1002);
  check(!hazeAkimbo::leftFor(0xFE001031),"next right shot is right");
  handTransaction.clear();check(!hazeAkimbo::leftFor(0xFE001031),"load boundary publication retired");
 }
 {
  ufg::Magazine left;left.capacity=9;left.loaded=5;left.sequence=9017;left.shots=17;left.fault=true;
  hazeAkimbo::SavedLeft archived{0xFE001031,hazeAkimbo::saveMagazine(left),0xFE002812};
  std::array<unsigned char,sizeof(archived)> bytes{};std::memcpy(bytes.data(),&archived,bytes.size());
  hazeAkimbo::SavedLeft decoded;std::memcpy(&decoded,bytes.data(),bytes.size());
  check(decoded.weapon==0xFE001031&&decoded.ammo==0xFE002812,"actual HAKL wire IDs survive roundtrip");
  ufg::Magazine restored;restored.capacity=9;hazeAkimbo::restoreMagazine(restored,decoded.magazine,true,10000);
  check(restored.loaded==5&&restored.shots==17&&restored.fault&&restored.sequence>10000,"actual v3 left suffix restores rounds sequence shots fault");
  hazeAkimbo::restoreMagazine(restored,decoded.magazine,false);
  check(restored.loaded==0&&restored.fault,"missing or wrong ammo proof never restores loaded rounds");
  const auto reset=hazeAkimbo::saveMagazine(left,true);check(reset.loaded==0&&reset.shots==17,"pending parts reset writes zero rounds");
  hazeAkimbo::restoreMagazine(restored,{},true);check(restored.loaded==0&&!restored.fault,"old UFGX v1/v2 defaults to empty left");
  left.capacity=9;left.loaded=8;const auto expanded=hazeAkimbo::saveMagazine(left);restored.capacity=7;hazeAkimbo::restoreMagazine(restored,expanded,true);
  check(restored.loaded==7,"capacity clamp applies to decoded left magazine");
 }

 {
  ufg::ShotTransaction tx;std::atomic_bool done=false,consistent=true;
  std::thread writer([&]{for(std::uint32_t token=1;token<20000;++token){tx.publish({token,0x1031,0x2812,17,true,5,false,(token&1u)!=0});tx.markClaimed(token);}done=true;});
  while(!done.load()){const auto value=tx.read();if(value.token&&value.left!=((value.token&1u)!=0))consistent=false;}
  writer.join();check(consistent.load(),"seqlock hand stays with its token under concurrent launch reads");
 }

 {
  const hazeAkimbo::PreparationContext owner{17,2,3,99,0xFE001031,42,9};
  hazeAkimbo::Preparation prep;Pair pair;pair.reload();const int rounds=pair.working.loaded,inventory=pair.inventory;
  prep.begin(owner,Hand::right);
  check(prep.advance(.016,owner,true)==hazeAkimbo::Preparation::Progress::waiting&&!pair.working.pending,"starting graph readiness does not request or consume a cartridge");
  check(!prep.ack(Hand::left,owner),"opposite hand ready ignored");
  auto stale=owner;stale.generation++;check(!prep.ack(Hand::right,stale),"old generation ready ignored");
  stale=owner;stale.instance++;check(!prep.ack(Hand::right,stale),"other physical instance ready ignored");
  stale=owner;stale.session++;check(!prep.ack(Hand::right,stale),"old save session ready ignored");
  stale=owner;stale.equipRevision++;check(!prep.ack(Hand::right,stale),"equip event fence ready ignored");
  stale=owner;stale.inputEpoch++;check(!prep.ack(Hand::right,stale),"holster draw input epoch ready ignored");
  stale=owner;stale.view=0;check(!prep.ack(Hand::right,stale),"perspective change ready ignored");
  stale=owner;stale.sneaking=true;check(!prep.ack(Hand::right,stale),"standing ready cannot acknowledge a new sneaking preparation");
  check(pair.working.loaded==rounds&&pair.inventory==inventory,"rejected readiness leaves ammunition unchanged");
  check(prep.ack(Hand::right,owner)&&!prep.ack(Hand::right,owner),"actual matching readiness acknowledged once");
  check(prep.advance(.016,owner,true)==hazeAkimbo::Preparation::Progress::acknowledged,"one update can hand real ready proof to firing path");
  prep.clear();check(!prep.ack(Hand::right,owner),"consumed ready cannot replay");
  prep.begin(owner,Hand::left);check(prep.advance(.351,owner,true)==hazeAkimbo::Preparation::Progress::expired,"350ms preparation limit grants no readiness");
  check(pair.working.loaded==rounds&&!pair.working.pending&&pair.inventory==inventory,"timeout never fires or spends ammo");
  prep.clear();prep.begin(owner,Hand::left);check(prep.advance(.01,owner,false)==hazeAkimbo::Preparation::Progress::invalid,"menu dodge sprint invalidates preparation");
 }

 {
  hazeAkimbo::AbilityState visual;
  check(!visual.matches(true,0x1234,1,1),"fresh visual lease needs one connection");
  visual.observe(true,0x1234,1,1);check(visual.matches(true,0x1234,1,1),"same ready 3D never reconnects each frame");
  check(!visual.matches(true,0x1235,1,1),"root 3D rebuild reconnects");
  check(!visual.matches(true,0x1234,2,1),"load or session boundary reconnects");
  check(!visual.matches(true,0x1234,1,2),"equip boundary reconnects");
  check(!visual.matches(false,0x1234,1,1),"sheathe removes only owned visual spell");
  visual.clear();check(!visual.matches(true,0x1234,1,1),"revert clears cached visual ownership");
 }

 {
  using E=hazeAkimbo::ReloadEvent;
  check(hazeAkimbo::reloadEvent("arrowattach")==E::attach&&hazeAkimbo::reloadEvent("hazeakimboreloaddoner")==E::doneRight&&
        hazeAkimbo::reloadEvent("hazeakimboreloaddonel")==E::doneLeft&&hazeAkimbo::reloadEvent("reloadstop")==E::engineStop,"actual Native event parser recognizes attachment dedicated hands and engine exit");
  check(!hazeAkimbo::reloadEvent("hazeakimboreadyr"),"firing readiness cannot complete reload");
  ReloadPair old;check(old.begin(Hand::right),"observed empty right reload starts");
  old.at(2.45);check(!old.record(E::engineStop),"observed graph-cut reloadStop is not hand-done proof");
  old.at(8.002);check(old.working.loaded==0&&old.working.reloading&&!old.working.attached&&!old.working.ended&&old.inventory==120,"old attach beyond graph cut reproduces no ammo grant even after minimum");
  old.cancel();check(old.working.loaded==0&&!old.working.reloading&&old.inventory==120,"old timeout cancel leaves inventory unchanged");
  ReloadPair fixed;check(fixed.begin(Hand::right),"fixed empty right reload starts");
  fixed.at(2.30);check(fixed.record(E::attach)&&fixed.working.loaded==0&&!fixed.working.ended,"new attachment alone grants nothing");
  fixed.at(2.366667);check(fixed.record(E::doneRight)&&fixed.working.loaded==0&&fixed.working.reloading,"new dedicated done before minimum grants nothing");
  fixed.at(2.471667);check(!fixed.record(E::engineStop)&&fixed.working.loaded==0,"early engine exit does not substitute for minimum");
  fixed.at(ReloadPair::minimum-.000001);check(fixed.working.loaded==0,"minimum minus one microsecond still zero");
  fixed.at(ReloadPair::minimum+.000001);check(!fixed.working.reloading&&fixed.working.loaded==7&&fixed.other().loaded==0&&fixed.inventory==120,"proved right fills once after existing minimum");
  check(!fixed.record(E::doneRight)&&!fixed.finish(),"duplicate completion never grants twice");
  check(hazeAkimbo::nextReload(fixed.working.loaded,fixed.other().loaded,7,fixed.inventory,false)==Hand::left,"right completion selects needed left continuation");
  const auto oldRight=fixed.context;check(fixed.begin(Hand::left),"next hand starts only after right completion");
  check(!fixed.record(E::doneRight)&&!fixed.record(E::doneLeft,oldRight),"new left rejects opposite hand and previous generation");
  fixed.prove(Hand::left);check(fixed.working.loaded==7&&fixed.other().loaded==7&&fixed.inventory==120,"corrected right then left ends R7 L7 without spending inventory");
  ReloadPair limited(10);limited.begin(Hand::right);limited.prove(Hand::right);limited.begin(Hand::left);limited.prove(Hand::left);
  check(limited.other().loaded==7&&limited.working.loaded==3&&limited.inventory==10,"low reserve corrected sequence ends R7 L3");
 }
 {
  using E=hazeAkimbo::ReloadEvent;
  ReloadPair missing;missing.begin(Hand::right);missing.at(3);
  check(missing.record(E::doneRight)&&missing.working.loaded==0&&!missing.working.attached,"dedicated completion without attachment cannot refill");
  check(missing.record(E::attach)&&missing.working.loaded==7,"out of order valid proof waits for both before refill");
  ReloadPair onlyAttach;onlyAttach.begin(Hand::right);onlyAttach.at(3);onlyAttach.record(E::attach);
  check(!onlyAttach.record(E::engineStop)&&onlyAttach.working.loaded==0,"generic engine stop plus attach still cannot prove right completion");
  onlyAttach.cancel();check(!onlyAttach.record(E::doneRight)&&onlyAttach.working.loaded==0,"cancel clears uncompleted proof");
  ReloadPair cancelBeforeMin;cancelBeforeMin.begin(Hand::right);cancelBeforeMin.at(2.30);cancelBeforeMin.record(E::attach);cancelBeforeMin.at(2.366667);cancelBeforeMin.record(E::doneRight);
  const auto canceled=cancelBeforeMin.context;cancelBeforeMin.cancel();check(cancelBeforeMin.working.loaded==0&&cancelBeforeMin.inventory==120,"cancel after both proof before minimum grants no ammo");
  cancelBeforeMin.begin(Hand::right);check(!cancelBeforeMin.record(E::attach,canceled)&&!cancelBeforeMin.record(E::doneRight,canceled),"old canceled action cannot acknowledge restarted same hand");
  ReloadPair cancelLeft;cancelLeft.begin(Hand::right);cancelLeft.prove(Hand::right);cancelLeft.begin(Hand::left);cancelLeft.at(2.30);cancelLeft.record(E::attach);cancelLeft.cancel();
  check(cancelLeft.other().loaded==7&&cancelLeft.working.loaded==0&&cancelLeft.inventory==120,"cancel left preserves only already completed right rounds");
 }
 {
  using E=hazeAkimbo::ReloadEvent;
  ReloadPair p;p.begin(Hand::right);p.at(3);const auto owner=p.context;
  auto reject=[&](hazeAkimbo::ReloadContext stale,const char* label){check(!p.record(E::attach,stale)&&!p.record(E::doneRight,stale)&&p.working.loaded==0,label);};
  auto changed=owner;changed.generation++;reject(changed,"reload proof rejects stale generation");
  changed=owner;changed.session++;reject(changed,"reload proof rejects stale session");
  changed=owner;changed.equipRevision++;reject(changed,"reload proof rejects equip boundary");
  changed=owner;changed.weapon++;reject(changed,"reload proof rejects different weapon");
  changed=owner;changed.instance++;reject(changed,"reload proof rejects different physical instance");
  changed=owner;changed.view=0;reject(changed,"reload proof rejects first person delivery in third person action");
  changed=owner;changed.sneaking=true;reject(changed,"reload proof rejects posture change");
  check(!p.record(E::attach,owner,false)&&!p.record(E::doneRight,owner,false),"reload proof requires player holder");
  check(!p.record(E::attach,owner,true,true)&&!p.record(E::doneRight,owner,true,true),"reload proof rejects before reloadStart dispatch");
  check(!p.record(E::attach,owner,true,false,false)&&!p.record(E::doneRight,owner,true,false,false),"reload proof requires live valid ammo/action context");
  check(p.working.loaded==0&&p.inventory==120,"every rejected proof leaves ammo unchanged");
  hazeAkimbo::ReloadProof first;changed=owner;changed.view=0;first.begin(changed,Hand::right);
  check(!first.active&&!first.record(E::doneRight,changed,true,false,true),"new proof protocol never activates for original first person reload");
 }

 std::printf("akimbo runtime: %d checks passed\n",checks);
}
