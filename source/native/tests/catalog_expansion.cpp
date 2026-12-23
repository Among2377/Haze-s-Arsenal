#include "../src/MerchantPolicy.h"
#include "../src/CarryPolicy.h"
#include "../src/ReloadMechanism.h"
#include "../src/ReloadPolicy.h"
#include "../src/ShotgunCatalog.h"
#include "../src/UpgradeKitPolicy.h"
#include <cassert>
#include <cstring>
#include <iostream>
int main(){
 using namespace hazeMerchant;
 LegacyState old{1,0xFFFFFFFFu,1,10,10,10};
 unsigned char bytes[24];std::memcpy(bytes,&old,24);LegacyState decoded{};std::memcpy(&decoded,bytes,24);
 auto migrated=migrate(decoded);assert(validState(migrated));assert(migrated.gunMask==0xFFFFFFFFULL);
 assert(migrated.silverUnlocked==1&&migrated.normalDay==10&&migrated.goldGunDay==10);
 auto newStock=advance(migrated,10,15,true);assert(newStock.guns==(eligibleGuns(15)&~0xFFFFFFFFULL));
 assert(!newStock.normal&&!newStock.silver&&!newStock.gold);
 assert(!advance(migrated,10,15,true).guns); // New guns added once, old bought guns stay bought.
 for(unsigned i=26;i<46;++i){assert(merchantGuns[i].available==(merchantGuns[i].local!=0x102A));if(merchantGuns[i].available)assert(migrated.gunMask&(1ULL<<i));}   // 102A deleted
 auto roundtrip=migrated;assert(!advance(roundtrip,10,15,true).guns);
 assert(advance(roundtrip,12,15,true).guns==eligibleGuns(15));
 assert(merchantGuns[31].local==0x101F&&merchantGuns[32].local==0x1020&&merchantGuns[45].local==0x102D);
 for(unsigned i=32;i<46;++i){
  assert(((eligibleGuns(15)&(1ULL<<i))!=0)==(merchantGuns[i].local!=0x102A));   // 102A deleted
  if(hazeCarry::longGun(i))assert(hazeCarry::choose(hazeCarry::none,hazeCarry::none,1ULL<<i)==i);
 }
 // Upgrading the held-stock build adds newly eligible guns once, preserves
 // bought older stock, removes obsolete high-tier unlock bits, and does not
 // advance ammo/gold refresh clocks or silver quest state.
 State held{1,eligibleGuns(10)&((1ULL<<26)-1),1,10,10,10};
 const auto oldMask=held.gunMask;
 auto approved=advance(held,10,10,true);
 assert(approved.guns==(eligibleGuns(10)&~oldMask));
 assert(!approved.gold&&!approved.normal&&!approved.silver);
 assert(!advance(held,10,10,true).guns);
 State legacyAll{1,merchantMask,0,10,10,10};
 assert(!advance(legacyAll,10,10,false).guns);
 assert(legacyAll.gunMask==eligibleGuns(10));
 auto unlocked=advance(legacyAll,10,15,false);
 assert(unlocked.guns==(eligibleGuns(15)&~eligibleGuns(10)));
 assert(!unlocked.silver&&!unlocked.normal&&!unlocked.gold);
 auto reloaded=legacyAll;
 assert(!advance(reloaded,10,15,false).guns);
 assert(advance(reloaded,12,15,false).guns==eligibleGuns(15));
 unsigned counts[3]{};
 for(const auto& gun:merchantGuns)if(gun.available)++counts[gun.level==1?0:gun.level==10?1:2];
 assert(counts[0]==11&&counts[1]==15&&counts[2]==19);   // Minigun joins the existing T3 stock.
 assert(!eligibleGuns(0)&&eligibleGuns(1)==eligibleGuns(9));
 assert(eligibleGuns(10)==eligibleGuns(14)&&eligibleGuns(15)==eligibleGuns(100));
 // Existing pre-change saves gain only the newly unlocked tier, once. No
 // ammunition/gold refresh is forced by changing gun thresholds.
 for(unsigned level:{10u,15u}){
  const auto previousEligible=eligibleGuns(level==10?1:10);
  State previous{1,previousEligible,1,10,10,10};
  auto changed=advance(previous,10,level,true);
  assert(changed.guns==(eligibleGuns(level)&~previousEligible));
  assert(!changed.normal&&!changed.silver&&!changed.gold);
  assert(!advance(previous,10,level,true).guns);
  auto saved=previous;assert(!advance(saved,10,level,true).guns);
 }
 for(unsigned id:{0x1019u,0x1021u}){
  assert(ufg::revolver(id)&&ufg::individualRounds(id));assert(!hazeShotgun::specification(id));
 }
 assert(hazeShotgun::specification(0x1024)->reload==hazeShotgun::ReloadType::DetachableMagazine);
 assert(hazeShotgun::specification(0x1025)->reload==hazeShotgun::ReloadType::ShellByShell);
 assert(!hazeShotgun::isPump(0x1024)&&!hazeShotgun::isPump(0x1025));
 for(unsigned i=0;i<variants.size();++i){
  if(variants[i].id==0x1021)assert(reloadTiming(i,true,false).length==5.5);
  if(variants[i].id==0x102C)assert(cycleTiming(true,false,i).length==2.0);
 }
 // (0.99.6): Marksmanship installed -> T2/T3 unlock at Marksmanship 30/50; else player level 10/15.
 for(const auto& g:merchantGuns)if(g.available)assert(g.level==1||g.level==10||g.level==15);
 for(unsigned level:{0u,1u,9u,10u,14u,15u,60u})assert(eligibleGuns(Progress{level})==eligibleGuns(level));
 const auto t1=tierGuns(1),t2=tierGuns(2),t3=tierGuns(3);
 assert(t1&&t2&&t3&&!(t1&t2)&&!(t2&t3)&&(t1|t2|t3)==eligibleGuns(15));
 assert(eligibleGuns(Progress{50,true,29})==t1);                   // high player level no longer unlocks with Marksmanship
 assert(eligibleGuns(Progress{1,true,30})==(t1|t2)&&eligibleGuns(Progress{1,true,49})==(t1|t2));
 assert(eligibleGuns(Progress{1,true,50})==(t1|t2|t3));
 assert(!tierUnlocked(2,Progress{60,true,29})&&tierUnlocked(2,Progress{1,true,30})&&!tierUnlocked(3,Progress{1,true,49})&&tierUnlocked(3,Progress{1,true,50}));
 assert(!tierUnlocked(2,Progress{9})&&tierUnlocked(2,Progress{10})&&!tierUnlocked(3,Progress{14})&&tierUnlocked(3,Progress{15}));
 {State ms{};auto first=advance(ms,1,Progress{20,true,25},true);assert(first.guns==t1);
  auto up=advance(ms,1.5f,Progress{20,true,31},true);assert(up.guns==t2&&!up.gold);   // T2 stock (and its kit) the moment it unlocks
  auto top=advance(ms,1.6f,Progress{20,true,55},true);assert(top.guns==t3);}
 for(const auto& kit:hazeUpgradeKits::catalog)assert(tierGuns(kit.nextTier)!=0);
 std::cout<<"PASS legacy 24-byte vendor migration, once-only high-slot stock, 64-bit IED favorites, new reload/cycle classes, marksmanship tier unlock\n";
}
