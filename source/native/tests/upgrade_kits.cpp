#include "../src/UpgradeKitPolicy.h"
#include "../src/MerchantPolicy.h"
#include <cassert>
#include <iostream>
#include <unordered_map>

namespace {
int checks=0;
void check(bool ok){++checks;assert(ok);}
struct Inventory {
 std::unordered_map<unsigned,int> kits;
 int removed=0,restored=0,commits=0,counted=0,actualRemove=1;
 bool commitOk=true;
 hazeUpgradeKits::Result run(unsigned current,bool allowed=true){
  const auto index=hazeUpgradeKits::forCurrentTier(current);
  const auto id=index?hazeUpgradeKits::catalog[*index].local:0u;
  return hazeUpgradeKits::transact(allowed&&index.has_value(),
   [&]{++counted;return kits[id];},
   [&](int n){removed+=n;kits[id]-=actualRemove;},
   [&](int n){restored+=n;kits[id]+=n;},
   [&]{++commits;return commitOk;});
 }
};
}
int main(){
 using namespace hazeUpgradeKits;
 check(catalog.size()==2);
 check(catalog[0].local==0x3520&&catalog[0].nextTier==2&&catalog[0].value==3000);
 check(catalog[1].local==0x3521&&catalog[1].nextTier==3&&catalog[1].value==6000);
 check(forCurrentTier(1)==0&&forCurrentTier(2)==1);
 check(!forCurrentTier(0)&&!forCurrentTier(3)&&!forCurrentTier(255));
 {Inventory i;i.kits[0x3520]=2;check(i.run(1)==Result::ok);check(i.kits[0x3520]==1&&i.removed==1&&i.commits==1&&i.restored==0);check(i.counted==2);}
 {Inventory i;i.kits[0x3521]=1;check(i.run(2)==Result::ok);check(i.kits[0x3521]==0&&i.removed==1&&i.commits==1);}
 {Inventory i;i.kits[0x3521]=9;check(i.run(1)==Result::missing);check(i.kits[0x3521]==9&&i.removed==0&&i.commits==0);}
 {Inventory i;i.kits[0x3520]=9;check(i.run(2)==Result::missing);check(i.kits[0x3520]==9&&i.removed==0&&i.commits==0);}
 {Inventory i;check(i.run(1)==Result::missing);check(i.removed==0&&i.restored==0&&i.commits==0);}
 // Highest tier / unsupported target fail before inventory access or mutation.
 for(unsigned tier:{0u,3u,255u}){Inventory i;i.kits[0x3520]=2;i.kits[0x3521]=2;check(i.run(tier)==Result::unavailable);check(i.counted==0&&i.removed==0&&i.commits==0);}
 {Inventory i;i.kits[0x3520]=2;check(i.run(1,false)==Result::unavailable);check(i.kits[0x3520]==2&&i.counted==0&&i.removed==0&&i.commits==0);}
 // A removal that did nothing must not grant a free tier. No weapon commit ran.
 {Inventory i;i.kits[0x3520]=2;i.actualRemove=0;check(i.run(1)==Result::consumptionFailed);check(i.kits[0x3520]==2&&i.commits==0&&i.restored==0);}
 // An unexpected loss of two kits is restored; weapon state stays untouched.
 {Inventory i;i.kits[0x3520]=3;i.actualRemove=2;check(i.run(1)==Result::consumptionFailed);check(i.kits[0x3520]==3&&i.commits==0&&i.restored==2);}
 // If instance allocation fails, give back exactly the one consumed kit.
 {Inventory i;i.kits[0x3520]=2;i.commitOk=false;check(i.run(1)==Result::commitFailed);check(i.kits[0x3520]==2&&i.removed==1&&i.restored==1&&i.commits==1);}
 // Multiple sequential operations use distinct tier kits. Nothing in this API
 // reads/removes gold: there is no gold parameter/callback or cost multiplier.
 {Inventory i;i.kits[0x3520]=1;i.kits[0x3521]=1;check(i.run(1)==Result::ok);check(i.run(2)==Result::ok);check(i.kits[0x3520]==0&&i.kits[0x3521]==0&&i.removed==2&&i.commits==2);}
 // Existing base-container additions are base + countDelta. A purchase saves -1;
 // reload retains it, while only the existing two-day plan tops stock back to one.
 {
  hazeMerchant::State s{1,hazeMerchant::eligibleGuns(1),0,10,10,10};
  int baseStock=1,delta=0;check(baseStock+delta==1);
  --delta;check(baseStock+delta==0);
  auto reopened=hazeMerchant::advance(s,10.1f,1,false);check(!reopened.gold);
  auto saved=s;auto reloaded=hazeMerchant::advance(saved,10.1f,1,false);check(!reloaded.gold&&baseStock+delta==0);
  auto later=hazeMerchant::advance(saved,12.f,1,false);check(later.gold);
  if(later.gold)delta+=hazeMerchant::topup(baseStock+delta,1);
  check(baseStock+delta==1);
  check(!hazeMerchant::advance(saved,12.f,1,false).gold);
  check(hazeMerchant::topup(2,1)==0&&hazeMerchant::topup(1,1)==0&&hazeMerchant::topup(0,1)==1);
 }
 std::cout<<"upgrade kits: "<<checks<<" checks passed\n";
}
