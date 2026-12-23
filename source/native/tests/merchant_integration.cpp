#include "../src/MerchantSupplyPolicy.h"
#include "../src/MerchantRefreshPolicy.h"
#include <bit>
#include <cstdlib>
#include <iostream>
#include <vector>

namespace {
using namespace hazeMerchant;
unsigned checks=0;
void check(bool ok,const char* why){++checks;if(!ok){std::cerr<<"FAIL: "<<why<<'\n';std::exit(1);}}
constexpr unsigned gunCount=static_cast<unsigned>(merchantGunDefaults.size());
constexpr unsigned normalBase=gunCount,silverBase=normalBase+hazeAmmo::count,goldKey=silverBase+hazeAmmo::count,kitBase=goldKey+1;
constexpr unsigned itemCount=kitBase+2;
enum class Kind{gun,normal,silver,gold,kit};
struct Attempt{Kind kind;unsigned index,key;int count;};
struct FakeShop {
 State state;
 SupplyReceipts receipts;
 RefreshGate gate;
 std::array<int,itemCount> counts{},limit{};
 std::array<bool,itemCount> available{};
 unsigned mutations=0,batches=0;
 int playerSales=0, saleRemovalLimit=100000;
 unsigned buybackRotations=0;
 FakeShop(){limit.fill(100000);available.fill(true);gate.reset(1,true);}
 void request(double now){check(gate.request(gate.epoch,RefreshReason::progress,now),"current event accepted");}
 bool poll(double now,float day,Progress progress,bool essentials=true,bool barter=false){
  if(!gate.due(now))return false;
  if(barter){gate.waitForBarter(now);return false;}
  if(!gate.take(now))return false;
  if(!essentials){gate.finish(false,now);return false;}
  const bool previouslyInitialized=state.initialized;
  const auto plan=scheduleSupply(state,receipts,day,progress,false);
  if(rotateBuybacks(previouslyInitialized,plan)){
   ++buybackRotations;
   playerSales-=std::min(saleRemovalLimit,dailyBuybackRemoval(DailyStockKind::buyback,playerSales,false,false));
  }
  const auto before=counts;std::vector<Attempt> batch;
  const auto queued=[&](Kind kind,unsigned index,unsigned key,std::int32_t& debt,int target){
   if(!available[key])return;
   const auto n=supplyRequest(debt,before[key],target);
   if(n)batch.push_back({kind,index,key,n});
  };
  for(unsigned i=0;i<gunCount;++i)if(receipts.pendingGuns&(std::uint64_t{1}<<i)){
   if(!available[i])continue;
   if(before[i]>=1)confirmGun(state,receipts,i);else batch.push_back({Kind::gun,i,i,1});
  }
  for(unsigned c=0;c<hazeAmmo::count;++c){
   queued(Kind::normal,c,normalBase+c,receipts.normalDebt[c],ammoTarget);
   queued(Kind::silver,c,silverBase+c,receipts.silverDebt[c],ammoTarget);
  }
  queued(Kind::gold,0,goldKey,receipts.goldDebt,goldTarget);
  for(unsigned k=0;k<2;++k)if(receipts.pendingKits&(1u<<k)){
   if(!available[kitBase+k])continue;
   if(before[kitBase+k]>=1)confirmKit(receipts,k);else batch.push_back({Kind::kit,k,kitBase+k,1});
  }
  // Fake only the engine inventory boundary: one immutable before snapshot,
  // synchronous add calls, then a distinct after snapshot. Production receipt
  // and request policies decide every acknowledgement/retry.
  ++batches;
  for(const auto& a:batch){counts[a.key]+=std::min(a.count,limit[a.key]);++mutations;}
  const auto after=counts;
  for(const auto& a:batch){
   if(a.kind==Kind::gun||a.kind==Kind::kit){
    if(after[a.key]-before[a.key]>=a.count){
     if(a.kind==Kind::gun)confirmGun(state,receipts,a.index);else confirmKit(receipts,a.index);
    }
   }else{
    auto& debt=a.kind==Kind::normal?receipts.normalDebt[a.index]:a.kind==Kind::silver?receipts.silverDebt[a.index]:receipts.goldDebt;
    confirmSupply(debt,before[a.key],after[a.key],a.count);
   }
  }
  gate.finish(!hasPendingSupply(receipts),now);return true;
 }
 void resume(){
  SavedStateV6 stored{state,1,1,receipts};const auto decoded=decodeSupplySaved(6,&stored,sizeof(stored));
  check(decoded.has_value(),"pending batch state serializes and decodes");state=decoded->merchant;receipts=decoded->supply;
  gate.reset(gate.epoch+1,true);
 }
};
unsigned indexOf(unsigned local){for(unsigned i=0;i<gunCount;++i)if(merchantGuns[i].local==local)return i;std::abort();}
}

int main(){
 using namespace hazeMerchant;
 const Progress p5{1,true,5},p30{1,true,30},p50{1,true,50},p100{1,true,100};
 const auto all=eligibleGuns(p100),t1=eligibleGuns(p5),t2=eligibleGuns(p30);
 const auto mini=indexOf(0x1030),m4=indexOf(0x1000);const auto miniBit=std::uint64_t{1}<<mini;
 check(gunCount==50&&std::popcount(all)==45,"test executes current 50-slot/45-active catalog");
 {
  using Kind=DailyStockKind;
  check(dailyBuybackRemoval(Kind::buyback,4,false,false)==4,"ordinary goods in Haze chest clear at rotation");
  check(dailyBuybackRemoval(Kind::buyback,4,true,false)==0,"protected authored/leveled/quest entries survive");
  check(dailyBuybackRemoval(Kind::partsOrGold,5000,false,false)==0,"gold and separately rotated parts are untouched");
  check(dailyBuybackRemoval(Kind::gunOrKit,2,false,true)==2,"catalog weapons and kits are replaced, not mistaken for new supply");
  check(dailyBuybackRemoval(Kind::normalAmmo,2100,false,true)==100,"cap normal ammo sold beyond the daily stock");
  check(dailyBuybackRemoval(Kind::normalAmmo,1950,false,true)==0,"preserve fungible ammo under the regular allowance");
  check(dailyBuybackRemoval(Kind::silverAmmo,25,false,false)==25,"premature silver sales do not unlock silver");
  check(dailyBuybackRemoval(Kind::silverAmmo,2100,false,true)==100,"unlocked silver uses the normal ammo cap");
  check(dailyBuybackRemoval(Kind::buyback,-1,false,true)==0,"missing or empty entries never produce removals");
 }
 {
  FakeShop s;s.playerSales=5;s.request(0);s.poll(0,50,p5);
  check(s.playerSales==5&&s.buybackRotations==0,"first supply has no established elapsed rotation clock");
  s.request(1);s.poll(1,50.99f,p50);
  check(s.playerSales==5&&s.buybackRotations==0,"same-day progress unlock preserves buyback goods");
  s.resume();s.request(2);s.poll(2,50.99f,p100);
  check(s.playerSales==5&&s.buybackRotations==0,"save and reload do not reset bought items early");
  s.available[normalBase+2]=false;s.saleRemovalLimit=4;s.request(3);
  check(!s.poll(3,51,p100,true,true)&&s.playerSales==5,"daily rotation cannot edit an open barter list");
  s.gate.barterClosed(s.gate.epoch,3.25);
  check(s.poll(3.5,51,p100)&&s.playerSales==1&&s.buybackRotations==1,"first safe daily refresh clears buyback once even if one removal fails");
  check(s.gate.pending&&s.receipts.normalDebt[2]==-1,"unrelated supply failure remains retryable");
  s.playerSales+=2;s.available[normalBase+2]=true;s.saleRemovalLimit=100;
  s.resume();s.request(4);s.poll(4,51.5f,p100);
  check(s.playerSales==3&&s.buybackRotations==1&&!s.gate.pending,"same-day restock retry after reload preserves later player sales");
  s.request(5);s.poll(5,52,p100);
  check(s.playerSales==0&&s.buybackRotations==2,"next daily rotation clears the remaining and new sales");
  s.playerSales=2;s.request(6);s.poll(6,49,p100);
  check(s.playerSales==2&&s.buybackRotations==2,"clock rewind does not fabricate a stock rotation");
 }
 {
  FakeShop s;s.available[mini]=false;s.available[normalBase+2]=false;s.request(0);
  check(s.poll(0,10,p100),"valid batch runs despite missing optional rows");
  check(std::popcount(s.state.gunMask)==44&&s.receipts.pendingGuns==miniBit,"missing Minigun does not block 44 healthy weapons");
  check(s.counts[normalBase]==2000&&s.counts[normalBase+2]==0&&s.receipts.normalDebt[2]==-1,"one missing ammunition form leaves only its own unobserved receipt");
  s.counts[m4]=0;s.counts[kitBase]=0;s.request(.5);check(s.poll(.5,10.1f,p100),"missing-row retry runs safely");
  check(s.counts[m4]==0&&s.counts[kitBase]==0,"retry of another missing item does not refill completed purchases");
  s.available[mini]=true;s.available[normalBase+2]=true;s.request(2);s.poll(2,10.2f,p100);
  check(s.state.gunMask==all&&!hasPendingSupply(s.receipts)&&!s.gate.pending,"fixed missing rows settle existing receipts");
 }
 {
  FakeShop s;s.limit[normalBase]=500;s.request(0);s.poll(0,5,p100);
  check(s.counts[normalBase]==500&&s.receipts.normalDebt[0]==1500,"500 of 2000 supplied leaves an exact 1500-unit receipt");
  s.counts[normalBase]-=200;s.resume();s.limit[normalBase]=100000;s.request(1);s.poll(1,5.1f,p100);
  check(s.counts[normalBase]==1800&&s.receipts.normalDebt[0]==0&&!s.gate.pending,"saved receipt retries remaining 1500 after a 200-unit purchase, not a fresh top-up");
  s.request(2);s.poll(2,5.2f,p100);check(s.counts[normalBase]==1800,"later dialogue keeps the purchased deficit");
 }
 {
  FakeShop s;s.request(0);check(!s.poll(0,20,p100,false),"missing essential stops batch before planning");
  check(!s.state.initialized&&s.state.goldGunDay==0&&s.state.gunMask==0&&!hasPendingSupply(s.receipts)&&s.mutations==0,"essential failure changes neither clocks, receipts nor inventory");
  check(s.gate.pending&&s.gate.attempts==1,"essential failure remains retryable");
  check(s.poll(.25,20,p100)&&s.state.gunMask==all,"available essential permits one later initialization");
 }
 {
  FakeShop s;s.request(0);check(!s.poll(0,10,p100,true,true),"request while barter owns entries is deferred");
  check(s.gate.pending&&s.gate.attempts==0&&s.mutations==0,"barter deferral consumes no receipt or retry attempt");
  s.gate.barterClosed(s.gate.epoch,1);
  check(!s.poll(1.24,10,p100)&&s.mutations==0,"close fence waits for entry teardown");
  check(s.poll(1.25,10,p100)&&s.state.gunMask==all,"queued progress request runs after close fence");
  const auto changed=s.mutations;s.gate.barterClosed(s.gate.epoch,2);s.poll(2.25,10,p100);
  check(s.mutations==changed&&!s.gate.pending,"unrelated merchant close alone creates no refresh");
 }
 {
  FakeShop s;s.gate.barterOpened(s.gate.epoch,false,0);s.gate.barterClosed(s.gate.epoch,1);
  check(!s.gate.pending&&!s.poll(1.25,10,p100),"other merchant direct barter never requests Haze stock");
  s.gate.barterOpened(s.gate.epoch,true,2);check(s.gate.pending,"direct ShowBarterMenu on Haze creates a pending refresh");
  check(!s.poll(2,10,p100,true,true)&&s.mutations==0,"direct Haze barter opening cannot mutate entries");
  s.gate.barterClosed(s.gate.epoch,3);
  check(!s.poll(3.24,10,p100)&&s.poll(3.25,10,p100),"direct Haze barter is supplied only after close plus 0.25 seconds");
 }
 {
  FakeShop s;s.request(0);const auto old=s.gate.epoch;s.gate.reset(old+1,true);
  check(!s.gate.request(old,RefreshReason::dialogue,1)&&!s.poll(1,10,p100),"new session discards older queued requests");
  s.gate.barterOpened(old,true,1);s.gate.barterClosed(old,2);
  check(!s.gate.pending&&s.mutations==0,"old barter lifecycle cannot revive a request");
  s.request(3);check(s.poll(3,10,p100)&&s.state.gunMask==all,"new session may create its own current request");
 }
 {
  FakeShop s;s.request(0);s.poll(0,7,p5);check(s.state.gunMask==t1,"skill 5 supplies T1");
  s.request(1);s.poll(1,7.1f,p30);check(s.state.gunMask==t2&&s.counts[kitBase]==1,"skill 30 adds T2");
  s.request(2);s.poll(2,7.2f,p50);check(s.state.gunMask==all&&s.counts[kitBase+1]==1,"skill 50 adds T3");
  const auto calls=s.mutations;s.request(3);s.poll(3,7.3f,p100);check(s.mutations==calls,"skill 100 does not duplicate already unlocked deliveries");
 }
 {
  FakeShop s;s.request(0);s.poll(0,7,{9,false,100});check(s.state.gunMask==eligibleGuns(9),"without module level 9 remains T1");
  s.request(1);s.poll(1,7.1f,{10,false,0});check(s.state.gunMask==eligibleGuns(10),"without module level 10 adds T2");
  s.request(2);s.poll(2,7.2f,{15,false,0});check(s.state.gunMask==all,"without module level 15 adds T3");
 }
 {
  const SavedStateV5 legacy{{1,all,0,40,40,40},1,1};
  const auto decoded=decodeSupplySaved(5,&legacy,sizeof(legacy));check(decoded.has_value(),"legacy completed state loads");
  FakeShop s;s.state=decoded->merchant;s.receipts=decoded->supply;
  for(unsigned i=0;i<gunCount;++i)if(t1&(std::uint64_t{1}<<i))s.counts[i]=1;
  s.request(0);s.poll(0,40.5f,p100);
  check(s.counts[m4]==0&&s.counts[mini]==0&&s.mutations==0,"ambiguous old all-complete mask with only T1 stock is not automatically refilled");
  check(s.state.goldGunDay==40,"legacy restock clock preserved");
  s.request(1);s.poll(1,41,p100);check(s.counts[m4]==1&&s.counts[mini]==1,"legacy ambiguity resolves at ordinary daily restock");
  s.counts[m4]=0;s.request(2);s.poll(2,41.1f,p100);check(s.counts[m4]==0,"post-restock purchase remains sold out on repeated refresh");
 }
 std::cout<<"merchant integration: "<<checks<<" checks passed\n";
}
