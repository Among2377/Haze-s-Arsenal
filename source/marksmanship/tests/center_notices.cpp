#include "CenterNotices.h"
#include "NoticePolicy.h"
#include "ProcLabels.h"
#include <iostream>
#include <cstdlib>
using namespace haze::marksmanship;
unsigned checks=0;void check(bool ok,const char* m){++checks;if(!ok){std::cerr<<m<<'\n';std::exit(1);}}
int main(){
 CenterNotices n;RefreshingStacks hit;IndependentStacks<2> run;NonRefreshingWindow cqb;
 double now=0;
 auto state=[&](unsigned id)->NoticeState{if(id==74){auto k=hit.count(now);return {k>0,k,5};}if(id==86){auto k=run.count(now);return {k>0,k,2};}return {cqb.active(now)};};
 auto format=[](unsigned id,NoticeState s,const std::string&){return procNoticeText(id==74?"HitRun":id==86?"RunGun":"CQB",1,s.stacks,s.cap);};
 auto render=[&]{return n.render(now,state,format);};
 hit.add(0,6,5);n.add(74,true,0);run.add(0,10);n.add(86,true,0);n.add(142,false,0,"DoubleTap");
 check(render()=="HitRun (1/5중첩)\nRunGun (1/2중첩)\nDoubleTap","three rows in activation order");
 now=2;hit.add(now,6,5);n.add(74,true,now);run.add(now,10);n.add(86,true,now);
 check(render()=="HitRun (2/5중첩)\nRunGun (2/2중첩)\nDoubleTap","refresh in place without duplicates");
 now=2.5;check(render()=="HitRun (2/5중첩)\nRunGun (2/2중첩)","instant proc expires independently");
 now=7.99;check(render().find("HitRun")!=std::string::npos,"refreshed six-second window retained");
 now=8;check(render()=="RunGun (2/2중첩)","upper row removed; lower compacted");
 now=10;check(render()=="RunGun (1/2중첩)","independent stack decays update same row");
 now=12;check(render().empty(),"last active effect expires exactly");
 now=20;cqb.start(now,8);n.add(77,true,now);n.add(175,false,now,"Failure");n.clearTemporary();check(render()=="CQB","MCM channel switch preserves active registered effects");
 n.clear();check(render().empty(),"weapon/reset/load clears registry");
 n.add(0,false,0,"bad");n.add(999,false,0,"bad");check(render().empty(),"invalid IDs bounded");
 {   // MCM bNoticePersistent off
  CenterNotices b;b.brief=true;bool on=true;
  auto st=[&](unsigned)->NoticeState{return {on};};auto fm=[](unsigned,NoticeState,const std::string&){return std::string("Steady");};
  b.add(15,true,0);check(b.render(0,st,fm)=="Steady","brief: shown when the effect starts");
  b.add(15,true,1);check(b.render(2.4,st,fm)=="Steady","brief: a re-add does not extend it");
  check(b.render(2.5,st,fm).empty(),"brief: hidden after 2.5 s while still active");
  b.add(15,true,3);check(b.render(3,st,fm).empty(),"brief: not again while the effect lasts");
  b.add(142,false,3,"DoubleTap");check(b.render(3,st,fm)=="DoubleTap","brief: instant rows unchanged");
  on=false;check(b.render(4,st,fm)=="DoubleTap","brief: the ended effect leaves the registry");
  on=true;b.add(15,true,6);check(b.render(6,st,fm)=="Steady","brief: shown again after it ended");
  CenterNotices c;c.add(15,true,0);c.brief=true;c.add(15,true,1);check(c.render(3.4,st,fm)=="Steady"&&c.render(3.5,st,fm).empty(),"brief: a row from before the switch gets 2.5 s");
 }
 for(unsigned id:{15,74,77,86,91,101,103,106,110,112,142,164})check(persistentProc(id),"persistent allowlist (adds 15/112/142)");
 check(bipodNotice==191&&persistentProc(bipodNotice)&&!procLabels[bipodNotice].empty(),"C-11 Z66: bipod brace row is persistent with a label");
 for(unsigned id:{2,10,40,51,111})check(!persistentProc(id),"nonpersistent allowlist; unused id2 has no label");
 for(auto power:{Power::deadEye,Power::curtainCall}){
  PowerController c;PowerVisualTail tail;float mana=500;int loaded=0;
  PowerContext ctx{42,power==Power::deadEye?WeaponClass::sniper:WeaponClass::dmr,true,false,false,false,30,30};
  check(c.activate(power,2,ctx,0,mana,loaded)==PowerFailure::none,"activate real policy");
  int shots=power==Power::deadEye?1:4;
  for(int i=0;i<shots;++i){auto shot=c.confirmedShot(42,2);if(shot.end)tail.ended(shot.end,2);else check(tail.visible(2)==Power::none,"nonfinal shot never starts tail");}
  check(!c.active(2)&&c.kind()==Power::none,"gameplay power ends at confirmed shot");
  check(c.remainingShots()==0,"tail cannot create extra rounds");
  check(tail.visible(2)==power&&tail.visible(2.2999)==power&&tail.visible(2.3)==Power::none,"visual-only 300ms deadline");
  tail.ended({42,true,power,PowerEndReason::cancelled},5);check(tail.visible(5)==Power::none,"cancel has no tail");
  tail.ended({42,true,power,PowerEndReason::expired},6);check(tail.visible(6)==Power::none,"expiry has no tail");
  tail.ended({42,true,power,PowerEndReason::shot},7);tail.clear();check(tail.visible(7)==Power::none,"weapon/load/new power can clear tail");
 }
 {   // power activation notices (171 + kind) are persistent but have no proc label; PowerHUD keeps their text
  for(unsigned id:{172u,173u,174u})check(procLabels[id].empty(),"power notices have no proc label");
  CenterNotices p;bool on=true;
  auto hud=[](unsigned id,NoticeState s,const std::string& text){return id<procLabels.size()&&!procLabels[id].empty()?procNoticeText(procLabels[id].data(),1,s.stacks,s.cap):text;};
  p.add(172,true,0,"과열이 발동되었습니다.");
  check(p.render(0,[&](unsigned){return NoticeState{on};},hud)=="과열이 발동되었습니다.","persistent power notice renders its own text");
  on=false;check(p.render(1,[&](unsigned){return NoticeState{on};},hud).empty(),"power notice leaves with the power");
 }
 std::cout<<"PASS "<<checks<<" center lifecycle and final-shot visual checks\n";
}
