#include "../src/MerchantSupplyPolicy.h"
#include <bit>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
unsigned checks=0;
void check(bool ok,const char* reason){++checks;if(!ok){std::cerr<<"FAIL: "<<reason<<'\n';std::exit(1);}}
using namespace hazeMerchant;
constexpr int unlimited=std::numeric_limits<int>::max();
struct Shop {
 State state;
 SupplyReceipts supply;
 std::array<int,merchantGuns.size()> guns{};
 std::array<int,hazeAmmo::count> normal{},silver{};
 std::array<int,2> kits{};
 int gold=0,gunLimit=unlimited,ammoLimit=unlimited,goldLimit=unlimited,kitLimit=unlimited;
 std::uint64_t missingGuns=0;
 unsigned missingNormal=0,missingSilver=0;
 bool missingGold=false;
 unsigned attempts=0,confirmed=0,partsCycles=0;

 void deliver(std::int32_t& debt,int& count,int target,int limit){
  const auto request=supplyRequest(debt,count,target);
  if(!request)return;
  const auto before=count;attempts+=request;count+=std::min(request,limit);
  confirmed+=confirmSupply(debt,before,count,request);
 }
 Restock run(float now,Progress p,bool silverEligible=false){
  const auto due=scheduleSupply(state,supply,now,p,silverEligible);
  if(due.gold)++partsCycles;
  for(unsigned i=0;i<guns.size();++i){
   const auto bit=std::uint64_t{1}<<i;
   if(!(supply.pendingGuns&bit)||(missingGuns&bit))continue;
   std::int32_t debt=-1;deliver(debt,guns[i],1,gunLimit);
   if(!debt)confirmGun(state,supply,i);
  }
  for(unsigned c=0;c<hazeAmmo::count;++c){
   if(!(missingNormal&(1u<<c)))deliver(supply.normalDebt[c],normal[c],ammoTarget,ammoLimit);
   if(!(missingSilver&(1u<<c)))deliver(supply.silverDebt[c],silver[c],ammoTarget,ammoLimit);
  }
  if(!missingGold)deliver(supply.goldDebt,gold,goldTarget,goldLimit);
  for(unsigned k=0;k<2;++k)if(supply.pendingKits&(1u<<k)){
   std::int32_t debt=-1;deliver(debt,kits[k],1,kitLimit);
   if(!debt)confirmKit(supply,k);
  }
  return due;
 }
 void roundTrip(){
  const SavedStateV6 raw{state,1,1,supply};
  const auto decoded=decodeSupplySaved(6,&raw,sizeof(raw));
  check(decoded.has_value(),"new merchant receipt record round trip");
  state=decoded->merchant;supply=decoded->supply;
 }
};
bool same(const State& a,const State& b){return a.initialized==b.initialized&&a.gunMask==b.gunMask&&a.silverUnlocked==b.silverUnlocked&&a.normalDay==b.normalDay&&a.silverDay==b.silverDay&&a.goldGunDay==b.goldGunDay;}
unsigned indexOf(unsigned local){for(unsigned i=0;i<merchantGuns.size();++i)if(merchantGuns[i].local==local)return i;std::abort();}
}

int main(){
 using namespace hazeMerchant;
 const Progress skill5{1,true,5},skill30{1,true,30},skill50{1,true,50},skill100{1,true,100};
 const auto all=eligibleGuns(skill100),t1=eligibleGuns(skill5),t12=eligibleGuns(skill30);
 const auto minigun=indexOf(0x1030),m4=indexOf(0x1000);
 const auto minigunBit=std::uint64_t{1}<<minigun,m4Bit=std::uint64_t{1}<<m4;
 check(std::popcount(all)==45&&std::popcount(all&~t1)==34,"current actual catalog: 45 weapons, 34 higher-tier weapons");
 {
  Shop s;s.run(10.f,skill5);check(s.state.gunMask==t1&&!hasPendingSupply(s.supply),"initial T1 stock receives actual confirmations");
  const auto clocks=s.state;
  s.run(10.1f,skill30);check(s.state.gunMask==t12&&s.kits[0]==1&&s.kits[1]==0,"Marksmanship 30 unlocks T2 and T2 kit immediately");
  check(s.state.goldGunDay==clocks.goldGunDay&&s.partsCycles==1,"unlock does not reset daily clock or rotate parts");
  s.run(10.2f,skill50);check(s.state.gunMask==all&&s.kits[1]==1,"Marksmanship 50 unlocks T3 immediately");
  const auto calls=s.attempts;s.run(10.3f,skill100);check(s.attempts==calls&&s.state.gunMask==all,"50 to 100 does not repeat existing supply");
  s.guns[m4]=0;s.kits[0]=0;s.normal[0]-=700;s.gold-=500;
  s.roundTrip();s.run(10.9f,skill100);
  check(s.guns[m4]==0&&s.kits[0]==0&&s.normal[0]==1300&&s.gold==3500,"normal sold-out inventory stays sold out after repeated dialogue/load");
  s.run(11.f,skill100);
  check(s.guns[m4]==1&&s.kits[0]==1&&s.normal[0]==2000&&s.gold==4000&&s.partsCycles==2,"daily cycle replenishes normally");
  const auto once=s.attempts;s.run(11.f,skill100);check(s.attempts==once&&s.partsCycles==2,"repeated daily event does not duplicate stock");
 }
 {
  Shop s;s.run(3.f,{1,false,100});check(s.state.gunMask==eligibleGuns(1),"without module use character level, ignore skill number");
  s.run(3.1f,{9,false,100});check(s.state.gunMask==eligibleGuns(9),"no T2 before character level 10");
  s.run(3.2f,{10,false,0});check(s.state.gunMask==eligibleGuns(10)&&s.kits[0]==1,"character level 10 unlocks T2 without module");
  s.run(3.3f,{14,false,0});check(s.state.gunMask==eligibleGuns(14)&&s.kits[1]==0,"no T3 before character level 15");
  s.run(3.4f,{15,false,0});check(s.state.gunMask==all&&s.kits[1]==1,"character level 15 unlocks T3 without module");
 }
 {
  Shop s;s.missingGuns=minigunBit;s.missingNormal=2;s.missingSilver=8;s.missingGold=true;
  s.run(7.f,skill100,true);
  check(s.state.gunMask==(all&~minigunBit)&&s.supply.pendingGuns==minigunBit,"one missing WEAP leaves only that WEAP unconfirmed");
  check(s.normal[0]==2000&&s.normal[1]==0&&s.silver[0]==2000&&s.silver[3]==0,"missing individual standard/silver ammo does not stop peers");
  check(s.supply.normalDebt[1]==-1&&s.supply.silverDebt[3]==-1&&s.supply.goldDebt==-1,"unavailable inventory retains unobserved target debt");
  s.roundTrip();s.kits[0]=0;s.guns[m4]=0;s.run(7.5f,skill100,true);
  check(s.kits[0]==0&&s.guns[m4]==0,"pending missing row must not refill purchased completed kit or gun");
  s.missingGuns=0;s.missingNormal=0;s.missingSilver=0;s.missingGold=false;s.run(7.6f,skill100,true);
  check(s.guns[minigun]==1&&s.state.gunMask==all&&!hasPendingSupply(s.supply),"newly available forms complete only pending receipts");
  check(s.guns[m4]==0&&s.kits[0]==0,"repair of missing row preserves normal purchase results");
 }
 {
  Shop s;s.missingGuns=minigunBit;s.run(1.f,skill100);s.guns[m4]=0;
  s.run(2.f,skill100);check(s.guns[m4]==1&&s.supply.pendingGuns==minigunBit&&s.partsCycles==2,"permanently missing row does not block healthy daily stock");
  s.guns[m4]=0;s.run(2.5f,skill100);check(s.guns[m4]==0&&s.partsCycles==2,"failed row retry cannot rerun successful daily cycle");
 }
 {
  Shop s;s.gunLimit=0;s.ammoLimit=0;s.goldLimit=0;s.kitLimit=0;s.run(5.f,skill100,true);
  check(s.state.gunMask==0&&s.supply.pendingGuns==all&&s.confirmed==0,"failed adds cannot mark guns supplied");
  check(s.supply.normalDebt[0]==2000&&s.supply.silverDebt[0]==2000&&s.supply.goldDebt==4000,"failed adds keep exact owed quantities");
  check(s.supply.pendingKits==3&&s.supply.unlockedKits==0,"failed kits remain pending independently");
  s.roundTrip();s.gunLimit=s.ammoLimit=s.goldLimit=s.kitLimit=unlimited;s.run(5.1f,skill100,true);
  check(s.state.gunMask==all&&!hasPendingSupply(s.supply),"all failed receipts retry correctly after save/load");
 }
 {
  Shop s;s.ammoLimit=1000;s.goldLimit=1500;s.run(10.f,skill100,true);
  check(s.normal[0]==1000&&s.supply.normalDebt[0]==1000&&s.gold==1500&&s.supply.goldDebt==2500,"partial add records observed amount, not attempted amount");
  s.normal[0]-=500;s.silver[0]-=300;s.gold-=500;s.roundTrip();
  s.ammoLimit=s.goldLimit=unlimited;s.run(10.1f,skill100,true);
  check(s.normal[0]==1500&&s.silver[0]==1700&&s.gold==3500,"retry supplies only missing receipt remainder after intervening purchases");
  check(!hasPendingSupply(s.supply),"partial completion can settle without topping up normal purchases");
  s.run(10.2f,skill100,true);check(s.normal[0]==1500&&s.silver[0]==1700&&s.gold==3500,"settled retry never refills purchased difference");
 }
 {
  std::int32_t debt=-1;check(supplyRequest(debt,0,2000)==2000&&debt==2000,"first snapshot creates debt");
  check(confirmSupply(debt,0,500,2000)==500&&debt==1500,"actual partial delta acknowledged");
  check(supplyRequest(debt,100,2000)==1500&&debt==1500,"lower stock due to purchase cannot increase fixed debt");
  check(supplyRequest(debt,1900,2000)==100&&debt==100,"external supply reduces the outstanding obligation, not just the next attempt");
  check(confirmSupply(debt,1900,2000,100)==100&&debt==0,"target reached leaves no debt that could refill a later purchase");
  check(supplyRequest(debt,0,2000)==0,"purchase after the capped delivery never revives an old obligation");
  check(supplyRequest(debt,2000,2000)==0&&debt==0,"external adequate stock settles pending debt");
  debt=2000;check(confirmSupply(debt,100,99,2000)==0&&debt==2000,"negative delta is no delivery");
  check(confirmSupply(debt,0,3000,2000)==2000&&debt==0,"unexpected extra stock cannot over-acknowledge attempt");
  debt=5;check(confirmSupply(debt,0,4,0)==0&&debt==5,"no attempt cannot consume a receipt");
 }
 {
  const State existing{1,all,1,40.5f,40.6f,40.7f};
  const LegacyState legacy{1,static_cast<std::uint32_t>(all),1,40.5f,40.6f,40.7f};
  const SavedStateV5 v5{existing,1,1};
  for(unsigned version=1;version<=5;++version){
   const auto record=version<=2?decodeSupplySaved(version,&legacy,sizeof(legacy)):version<=4?decodeSupplySaved(version,&existing,sizeof(existing)):decodeSupplySaved(version,&v5,sizeof(v5));
   check(record.has_value(),"all historical merchant formats decode to v6");
   const auto expected=version<=2?migrate(legacy):existing;
   check(same(record->merchant,expected),"old purchase masks and fractional restock dates preserved");
   check(record->ammoMigrated==(version==2||version==4||version==5)&&record->partsReady==(version==5),"old explicit flags preserved");
   if(version>=3){
    Shop s;s.state=record->merchant;s.supply=record->supply;s.run(40.9f,skill100,true);
    check(s.attempts==0&&!hasPendingSupply(s.supply),"legacy acknowledged empty inventory is conservatively treated as sold out");
    check(s.state.normalDay==40.5f&&s.state.silverDay==40.6f&&s.state.goldGunDay==40.7f,"legacy migration does not restart existing clocks");
    s.run(41.7f,skill100,true);check(s.state.gunMask==all&&s.guns[minigun]==1,"legacy sold-out state recovers only at natural daily restock");
   }
  }
  // v1/v2 masks have only 32 slots: genuine new slots remain immediate unlocks.
  auto old=*decodeSupplySaved(2,&legacy,sizeof(legacy));
  Shop oldShop;oldShop.state=old.merchant;oldShop.supply=old.supply;oldShop.run(40.9f,skill100,true);
  check(oldShop.guns[minigun]==1&&oldShop.guns[indexOf(0x1004)]==0,"old 32-bit masks acquire new slots without refilling acknowledged old purchases");
 }
 {
  SavedStateV6 good{{1,all,1,10.f,10.f,10.f},1,1,{}};
  good.supply.pendingGuns=minigunBit;good.supply.normalDebt[0]=1000;good.supply.silverDebt[2]=-1;good.supply.goldDebt=500;good.supply.pendingKits=2;good.supply.unlockedKits=3;
  const auto resumed=decodeSupplySaved(6,&good,sizeof(good));
  check(resumed&&resumed->supply.pendingGuns==minigunBit&&resumed->supply.normalDebt[0]==1000&&resumed->supply.silverDebt[2]==-1&&resumed->supply.goldDebt==500&&resumed->supply.pendingKits==2,"v6 saves exact incomplete supply receipts");
  for(unsigned version=0;version<=7;++version)for(std::size_t size=0;size<=sizeof(good)+8;++size){
   if((version>=1&&version<=2&&size==24)||(version>=3&&version<=4&&size==32)||(version==5&&size==40)||(version==6&&size==sizeof(good)))continue;
   check(!decodeSupplySaved(version,&good,size),"unknown versions or mismatched record sizes rejected");
  }
  check(!decodeSupplySaved(6,nullptr,sizeof(good)),"null v6 payload rejected");
  for(int bad:{-2,2001,unlimited}){
   auto s=good;s.supply.normalDebt[0]=bad;check(!decodeSupplySaved(6,&s,sizeof(s)),"invalid standard-ammo debt rejected");
   s=good;s.supply.silverDebt[0]=bad;check(!decodeSupplySaved(6,&s,sizeof(s)),"invalid silver-ammo debt rejected");
  }
  for(int bad:{-2,4001,unlimited}){auto s=good;s.supply.goldDebt=bad;check(!decodeSupplySaved(6,&s,sizeof(s)),"invalid gold debt rejected");}
  for(unsigned bad:{4u,0xFFFFFFFFu}){
   auto s=good;s.supply.pendingKits=bad;check(!decodeSupplySaved(6,&s,sizeof(s)),"unknown kit pending bits rejected");
   s=good;s.supply.unlockedKits=bad;check(!decodeSupplySaved(6,&s,sizeof(s)),"unknown kit receipt bits rejected");
  }
  {auto s=good;s.supply.pendingGuns=std::uint64_t{1}<<63;check(!decodeSupplySaved(6,&s,sizeof(s)),"unknown gun receipt bits rejected");}
  {auto s=good;s.merchant.gunMask=std::uint64_t{1}<<63;check(!decodeSupplySaved(6,&s,sizeof(s)),"unknown completed gun bits rejected");}
 }
 {
  Shop s;s.run(20.f,skill100);s.guns[m4]=0;s.normal[0]=0;
  for(float bad:{-1.f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}){
   const auto before=s.state;const auto due=s.run(bad,skill100,true);
   check(same(s.state,before)&&!due.guns&&!due.normal&&!due.silver&&!due.gold&&s.guns[m4]==0&&s.normal[0]==0,"invalid clock cannot schedule replenishment");
  }
  s.run(19.f,skill100);check(s.guns[m4]==0&&s.normal[0]==0,"clock reversal cannot duplicate purchases");
  s.run(19.99f,skill100);check(s.guns[m4]==0&&s.normal[0]==0,"fractional day after reversal still sold out");
  s.run(20.f,skill100);check(s.guns[m4]==1&&s.normal[0]==2000,"next full natural day after reversal restocks once");
 }
 {   // at most 20 per tier per cycle, random, stable for one seed, independent tiers.
  std::vector<unsigned> tiers;for(unsigned i=0;i<70;++i)tiers.push_back(i<12?1:i<27?2:i<57?3:0);   // T1 12, T2 15, T3 30, 13 off
  const auto a=dailyGunPicks(tiers,daySeed(10.25f)),b=dailyGunPicks(tiers,daySeed(10.25f)),c=dailyGunPicks(tiers,daySeed(11.25f));
  unsigned n[4]{};for(std::size_t i=0;i<tiers.size();++i)if(a[i])++n[tiers[i]];
  check(n[1]==12&&n[2]==15&&n[3]==20&&n[0]==0,"daily guns: a pool of 20 or less sells all, a larger pool exactly 20, none unoffered");
  check(a==b,"daily guns: the same cycle day gives the same list (reload / reopen)");
  check(a!=c,"daily guns: the next cycle day re-rolls the large tier");
  auto onlyT3=tiers;for(auto& t:onlyT3)if(t!=3)t=0;
  const auto d=dailyGunPicks(onlyT3,daySeed(10.25f));bool same=true;for(std::size_t i=0;i<tiers.size();++i)if(tiers[i]==3)same&=a[i]==d[i];
  check(same,"daily guns: locking / unlocking other tiers keeps a tier's picks");
  std::vector<unsigned> seen(tiers.size(),0);for(unsigned day=0;day<400;++day){const auto p=dailyGunPicks(tiers,daySeed(static_cast<float>(day)+.5f));for(std::size_t i=0;i<p.size();++i)seen[i]+=p[i];}
  bool fair=true;for(std::size_t i=27;i<57;++i)fair&=seen[i]>200&&seen[i]<340;   // expected 400 x 20/30 = 267
  check(fair,"daily guns: every T3 gun is offered about 2/3 of the days");
 }
 std::cout<<"merchant supply: "<<checks<<" checks passed\n";
}
