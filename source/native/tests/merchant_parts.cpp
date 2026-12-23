#include <algorithm>
#include "../src/MerchantPolicy.h"
#include "../src/MerchantPartsPolicy.h"
#include <cassert>
#include <iostream>
#include <limits>
#include <map>
#include <set>

namespace {
int checks=0;
void check(bool value){++checks;assert(value);}
bool same(const hazeMerchant::State& a,const hazeMerchant::State& b){
 return a.initialized==b.initialized&&a.gunMask==b.gunMask&&a.silverUnlocked==b.silverUnlocked&&
        a.normalDay==b.normalDay&&a.silverDay==b.silverDay&&a.goldGunDay==b.goldGunDay;
}
struct Inventory{
 std::vector<int> items{5,0,2,0,9,0};
 // Unrelated vendor stock must never be part of the mutation domain.
 std::vector<int> other{4000,2000,2000,1,1,1};
 int reads=0,removes=0,adds=0;
 int skipRemove=-1,skipAdd=-1,extraAdd=-1;
 bool corruptRollback=false;
 hazeMerchantParts::Result replace(const std::vector<int>& target){
  return hazeMerchantParts::replace(target,[&]{++reads;return items;},[&](std::size_t i,int n){
   ++removes;if(static_cast<int>(i)!=skipRemove)items[i]=std::max(0,items[i]-n);
  },[&](std::size_t i,int n){
   ++adds;if(static_cast<int>(i)!=skipAdd){items[i]+=n;if(static_cast<int>(i)==extraAdd){++items[i];extraAdd=-1;}}
   if(corruptRollback&&n>1)++items[i];
  });
 }
};
}
int main(){
 using namespace hazeMerchantParts;
 check(stockCount==6&&minimumProducts==5);   // five slot kits are enough to restock
 check(stockCount==6);   // the minimum; seven core kits are all sold, stockCount stays the minimum;   // six distinct products per restock (five slot kits + the paint kit; was five, three)
 int calls=0;
 for(std::size_t n:{0u,1u,2u,3u,4u,5u,65u})check(!select(n,[&](std::size_t){++calls;return 0u;}));
 check(calls==0);
 for(std::size_t n=6;n<=64;++n){
  auto first=select(n,[](std::size_t){return std::size_t{0};});
  auto last=select(n,[](std::size_t bound){return bound-1;});
  check(first&&last);check(std::set(first->begin(),first->end()).size()==6);
  check(std::set(last->begin(),last->end()).size()==6);
  for(auto i:*last)check(i<n);
 }
 check(!select(11,[](std::size_t bound){return bound;}));
 check(!select(11,[](std::size_t){return std::numeric_limits<std::size_t>::max();}));
 // All 8*7*6*5*4*3 equally probable partial-shuffle paths: every unordered product
 // set of six appears exactly 6! times; every product has identical inclusion weight.
 std::map<std::array<std::size_t,6>,int> sets;std::array<int,8> frequency{};
 for(std::size_t a=0;a<8;++a)for(std::size_t b=0;b<7;++b)for(std::size_t c=0;c<6;++c)for(std::size_t d=0;d<5;++d)for(std::size_t e=0;e<4;++e)for(std::size_t f=0;f<3;++f){
  std::array<std::size_t,6> offsets{a,b,c,d,e,f};std::size_t used=0;
  auto selected=select(8,[&](std::size_t bound){check(bound==8-used);return offsets[used++];});
  check(selected&&used==6);auto key=*selected;std::sort(key.begin(),key.end());
  check(std::adjacent_find(key.begin(),key.end())==key.end());++sets[key];for(auto i:key)++frequency[i];
 }
 check(sets.size()==28);for(const auto& [key,n]:sets)check(n==720);
 for(int n:frequency)check(n==15120);
 check(!validTarget({})&&!validTarget({1,1})&&!validTarget({5,0,0})&&!validTarget({2,1,1,1,0}));
 check(!validTarget({1,1,1,1,-1,1,1})&&!validTarget({1,1,1,1,1,1,1}));check(validTarget({1,0,1,1,1,1,1}));
 {Inventory i;i.items.push_back(3);i.other.push_back(7);const auto untouched=i.other;check(i.replace({1,1,1,1,0,1,1})==Result::ok);
  check(i.items==std::vector<int>({1,1,1,1,0,1,1}));check(i.other==untouched);check(i.reads==3&&i.removes==4&&i.adds==6);}
 {Inventory i;i.items={0,0,0,0,0,0,0};check(i.replace({1,1,1,1,1,1,0})==Result::ok);check(i.removes==0&&i.adds==6);}
 // A previously sold/bulk stock is replaced, not topped up or accumulated.
 {Inventory i;i.items={1000,5,20,7,0,4,0};check(i.replace({1,0,1,1,1,1,1})==Result::ok);
  check(i.items==std::vector<int>({1,0,1,1,1,1,1}));}
 {Inventory i;i.items.push_back(0);const auto original=i.items;i.skipRemove=2;check(i.replace({1,1,1,1,0,1,1})==Result::mutationFailed);check(i.items==original);}
 {Inventory i;i.items.push_back(0);const auto original=i.items;i.skipAdd=3;check(i.replace({1,1,1,1,0,1,1})==Result::mutationFailed);check(i.items==original);}
 {Inventory i;i.items.push_back(0);const auto original=i.items;i.extraAdd=3;check(i.replace({1,1,1,1,0,1,1})==Result::mutationFailed);check(i.items==original);}
 {Inventory i;i.items.push_back(0);i.skipAdd=3;i.corruptRollback=true;check(i.replace({1,1,1,1,0,1,1})==Result::rollbackFailed);}
 for(const auto& target:std::vector<std::vector<int>>{{},{1,1,0,0,0,0,0},{2,1,1,1,0,0,0},{1,1,1,1,1}}){
  Inventory i;i.items.push_back(0);const auto original=i.items;check(i.replace(target)==Result::invalid);check(i.items==original&&i.removes==0&&i.adds==0);
 }
 {Inventory i;i.items.push_back(0);i.items[0]=-1;check(i.replace({1,1,1,1,0,1,1})==Result::invalid);check(i.removes==0&&i.adds==0);}

 using namespace hazeMerchant;
 const State original{1,eligibleGuns(15),1,10.25f,10.5f,10.f};
 check(sizeof(LegacyState)==24&&sizeof(State)==32&&sizeof(SavedStateV5)==40);
 const LegacyState old{1,0x7FFFFFFFu,1,10.25f,10.5f,10.f};
 for(unsigned version:{1u,2u}){
  auto saved=decodeSaved(version,&old,sizeof(old));check(saved.has_value());
  check(saved->merchant.initialized==1&&saved->merchant.gunMask==0x7FFFFFFFu&&saved->merchant.normalDay==10.25f&&saved->merchant.silverDay==10.5f&&saved->merchant.goldGunDay==10.f);
  check(saved->ammoMigrated==(version==2)&&saved->partsReady==0);
 }
 for(unsigned version:{3u,4u}){
  auto saved=decodeSaved(version,&original,sizeof(original));check(saved&&same(saved->merchant,original));
  check(saved->ammoMigrated==(version==4)&&saved->partsReady==0);
 }
 for(unsigned ammo:{0u,1u})for(unsigned ready:{0u,1u}){
  SavedStateV5 stored{original,ammo,ready};auto saved=decodeSaved(5,&stored,sizeof(stored));
  check(saved&&same(saved->merchant,original)&&saved->ammoMigrated==ammo&&saved->partsReady==ready);
 }
 SavedStateV5 stored{original,1,1};
 check(!decodeSaved(5,nullptr,sizeof(stored))&&!decodeSaved(0,&stored,sizeof(stored))&&!decodeSaved(6,&stored,sizeof(stored)));
 for(unsigned version=1;version<=5;++version)for(std::size_t size=0;size<=48;++size){
  if((version<=2&&size==24)||(version>=3&&version<=4&&size==32)||(version==5&&size==40))continue;
  check(!decodeSaved(version,&stored,size));
 }
 for(unsigned invalid:{2u,100u,std::numeric_limits<unsigned>::max()}){
  auto corrupt=stored;corrupt.ammoMigrated=invalid;check(!decodeSaved(5,&corrupt,sizeof(corrupt)));
  corrupt=stored;corrupt.partsReady=invalid;check(!decodeSaved(5,&corrupt,sizeof(corrupt)));
 }
 {auto corrupt=stored;corrupt.merchant.initialized=0;check(!decodeSaved(5,&corrupt,sizeof(corrupt)));}
 for(float bad:{-1.f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()}){
  auto corrupt=stored;corrupt.merchant.goldGunDay=bad;check(!decodeSaved(5,&corrupt,sizeof(corrupt)));
 }
 // A v4 existing save gets parts once without resetting any restock dates.
 auto saved=*decodeSaved(4,&original,sizeof(original));
 auto plan=advance(saved.merchant,10.6f,15,true);check(!plan.gold&&!plan.normal&&!plan.silver);
 check(due(saved.partsReady,plan.gold));saved.partsReady=1;
 const auto reloaded=*decodeSaved(5,&saved,sizeof(saved));check(!due(reloaded.partsReady,false));
 check(same(reloaded.merchant,saved.merchant));
 // Ammo retains its existing daily clock; merchandise now also uses one day.
 // Reopening/reloading/clock reversal never rerolls.
 plan=advance(saved.merchant,11.f,15,true);check(!plan.normal&&plan.gold&&due(true,plan.gold));
 plan=advance(saved.merchant,11.3f,15,true);check(plan.normal&&!plan.gold&&!due(true,plan.gold));
 plan=advance(saved.merchant,11.99f,15,true);check(!plan.gold&&!due(true,plan.gold));
 plan=advance(saved.merchant,12.f,15,true);check(plan.gold&&due(true,plan.gold));
 check(!advance(saved.merchant,12.f,15,true).gold);
 check(!advance(saved.merchant,9.f,15,true).gold&&!due(true,false));
 check(!advance(saved.merchant,9.99f,15,true).gold);
 check(advance(saved.merchant,10.f,15,true).gold);
 // Failed rotations remain pending, including across save/load, independently
 // of the already committed gold/kit clock. A successful retry clears pending.
 saved.partsReady=0;auto pending=*decodeSaved(5,&saved,sizeof(saved));
 check(due(pending.partsReady,false));pending.partsReady=1;check(!due(pending.partsReady,false));
 check(topup(0,1)==1&&topup(1,1)==0&&topup(2,1)==0); // kits still top up, never purge
 // Exact day boundaries, fractional clocks, long waits and old save dates.
 // These exercise the production policy; no live chest mutations are simulated.
 for(unsigned level:{1u,9u,10u,14u,15u,50u})for(bool silver:{false,true}){
  State clock;advance(clock,20.25f,level,silver);
  const auto mask=eligibleGuns(level);
  auto early=advance(clock,std::nextafter(21.25f,0.f),level,silver);
  check(!early.guns&&!early.gold&&!early.normal&&!early.silver);
  auto boundary=advance(clock,21.25f,level,silver);
  check(boundary.guns==mask&&boundary.gold&&boundary.normal&&boundary.silver==silver);
  auto sameTime=advance(clock,21.25f,level,silver);
  check(!sameTime.guns&&!sameTime.gold&&!sameTime.normal&&!sameTime.silver);
  auto delayed=advance(clock,31.25f,level,silver);
  check(delayed.guns==mask&&delayed.gold&&delayed.normal&&delayed.silver==silver);
  check(clock.goldGunDay==31.25f); // one rotation, no ten-day catch-up loop
  SavedStateV5 persisted{clock,1,1};const auto resumed=*decodeSaved(5,&persisted,sizeof(persisted));
  check(!due(resumed.partsReady,false));
  auto loaded=resumed.merchant;check(!advance(loaded,31.25f,level,silver).gold);
 }
 // An existing 2-day-era save is eligible after 24 hours, without migration or
 // resetting its saved clock. A partial day must not refill just because loaded.
 for(unsigned version:{1u,2u,3u,4u,5u}){
  State prior{1,eligibleGuns(15),1,40.5f,40.5f,40.5f};
  LegacyState priorLegacy{1,static_cast<std::uint32_t>(prior.gunMask),1,40.5f,40.5f,40.5f};
  SavedStateV5 priorV5{prior,1,1};
  const auto decoded=version<=2?decodeSaved(version,&priorLegacy,sizeof(priorLegacy)):
   version<=4?decodeSaved(version,&prior,sizeof(prior)):decodeSaved(version,&priorV5,sizeof(priorV5));
  check(decoded.has_value());auto oldClock=decoded->merchant;
  check(!advance(oldClock,41.49f,15,true).gold);
  check(advance(oldClock,41.5f,15,true).gold);
  check(!advance(oldClock,41.5f,15,true).gold);
 }
 // Invalid day inputs cannot advance persisted stock clocks.
 for(float invalid:{-1.f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}){
  State untouched{1,eligibleGuns(15),1,50.f,50.f,50.f};const auto before=untouched;
  const auto result=advance(untouched,invalid,15,true);
  check(!result.guns&&!result.gold&&!result.normal&&!result.silver&&same(before,untouched));
 }
 std::cout<<"merchant parts: "<<checks<<" checks passed\n";
}
