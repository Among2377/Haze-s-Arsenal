#include "../src/PartInventoryPolicy.h"
#include "../src/PartKitPolicy.h"
#include "../src/UpgradeKitPolicy.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
using namespace hazeMods;
static Catalog load(const char* path){Catalog c;std::ifstream in(path,std::ios::binary);assert(in);std::string s;while(std::getline(in,s))parseLine(c,s);assert(c.valid());return c;}
int main(int argc,char** argv){
 assert(argc==2);const auto c=load(argv[1]);assert(c.parts.size()==31);   // part_043 (sold as the shared 0x3500)   // part_039~042
 assert(hazePartItems::catalog.size()==24);   // 4 purchase products 0x3542~0x3545   // scopes 014/016 and generic dot deleted   // suppressor, dot sight; r9: + 17 attachment types
 std::set<unsigned> sale;
 for(const auto& p:c.parts)if(p.usable&&hazePartItems::saleEnabled(p.item))sale.insert(hazePartItems::canonical(p.item));
 assert(sale.size()==24&&sale.contains(0x3542)&&sale.contains(0x3543)&&sale.contains(0x3544)&&sale.contains(0x3545)&&!sale.contains(0x350e)&&!sale.contains(0x3510)&&sale.contains(0x3512)&&!sale.contains(0x3513)&&!sale.contains(0x3530)&&sale.contains(0x3540));   // one suppressor item   // G19: both scopes on sale; r9: generic suppressor/dot retired
 // P5a: every Haze part is paid with the kit of its slot - five kits, one
 // fixed price per slot. The old products stay the display identity (one row per product, shared names).
 std::set<unsigned> physical;
 for(std::size_t i=0;i<c.parts.size();++i){
  const auto& p=c.parts[i];const auto local=hazePartInventory::physicalItemLocal(p);
  const auto* kit=hazePartKits::of(local);
  assert(kit&&kit->slot==static_cast<unsigned>(p.slot));
  assert(hazePartInventory::family(c,i)==std::vector<unsigned>{local});
  physical.insert(local);
 }
 assert(physical.size()==5&&physical.contains(0x3547)&&physical.contains(0x354B));
 assert(hazePartKits::catalog[0].value==5000&&hazePartKits::catalog[1].value==4000&&hazePartKits::catalog[2].value==5000&&hazePartKits::catalog[3].value==5000&&hazePartKits::catalog[4].value==4000);
 assert(hazePartKits::catalog.size()==7&&hazePartKits::catalog[6].local==0x354D&&hazePartKits::catalog[6].value==5000&&hazePartKits::of(0x354D));   // receiver
 for(const auto& k:hazePartKits::catalog)assert(!hazePartItems::saleEnabled(k.local)&&hazePartItems::canonical(k.local)==k.local);   // not an old product
 auto foreign=c.parts[0];foreign.item=0x3501;foreign.itemPlugin="Other.esp";
 assert(hazePartInventory::physicalItemLocal(foreign)==0x3501); // never remap another plugin
 assert(hazePartInventory::family(c,0)==std::vector<unsigned>{0x3547});
 for(std::size_t i=0;i<6;++i){
  assert(hazePartItems::canonical(c.parts[i].item)==0x3500);
  assert(hazePartItems::sharedName(c.parts[i].item)=="대용량 탄창");
  assert(c.parts[i].gold==4500);   // user price (old product value; the kit price is the cost now)
 }
 for(std::size_t i=6;i<c.parts.size();++i){
  if(c.parts[i].id=="part_018"||c.parts[i].id=="part_020"){assert(hazePartItems::canonical(c.parts[i].item)==0x3512);continue;}
  if(c.parts[i].id=="part_021"||c.parts[i].id=="part_038"){assert(hazePartItems::canonical(c.parts[i].item)==0x3530);continue;}
  if(c.parts[i].id=="part_043"){assert(hazePartItems::canonical(c.parts[i].item)==0x3500&&hazePartItems::sharedName(c.parts[i].item)=="대용량 탄창");continue;}
  assert(hazePartItems::sharedName(c.parts[i].item).empty());
 }
 assert(hazePartInventory::family(c,99).empty());
 assert(hazePartItems::canonical(0x3520)==0x3520&&!hazePartItems::saleEnabled(0x3520));

 // One shared item row, but every gun still selects its own original effect ID.
 for(std::size_t row=0;row<hazeRegistry::originals;++row){
  const auto shown=hazePartInventory::displayParts(c,row);assert(shown.size()==24);   // G19 scopes; r9 attachment types; 4
  std::set<unsigned> seen;std::size_t sharedRows=0,allowedShared=0;
  for(std::size_t i=0;i<6;++i)allowedShared+=c.parts[i].allowed[row];
  assert(allowedShared<=1); // no ambiguous magazine effect for the same gun
  for(const auto i:shown){
   assert(c.parts[i].usable);const auto canonical=hazePartItems::canonical(c.parts[i].item);
   assert(seen.insert(canonical).second);
   if(canonical==0x3500){++sharedRows;if(allowedShared)assert(c.parts[i].allowed[row]);}
  }
  assert(sharedRows==1);
 }
 assert(hazePartInventory::displayParts(c,std::nullopt).size()==24);   // 4
 const auto hk=*rowOfLocal(0x801),mp5=*rowOfLocal(0x100B),p90=*rowOfLocal(0x1003);
 const auto ar=*c.find("demo_magazine"),smg=*c.find("part_001");
 auto shown=hazePartInventory::displayParts(c,hk);assert(std::find(shown.begin(),shown.end(),ar)!=shown.end());
 shown=hazePartInventory::displayParts(c,mp5);assert(std::find(shown.begin(),shown.end(),smg)!=shown.end());
 shown=hazePartInventory::displayParts(c,p90);assert(std::find(shown.begin(),shown.end(),smg)==shown.end());
 Loadout l;l.parts[static_cast<std::size_t>(Slot::magazine)]=static_cast<std::int16_t>(ar);
 assert(capacity(variants[hk].capacity,*combine(c,l))==36);
 l.parts[static_cast<std::size_t>(Slot::magazine)]=static_cast<std::int16_t>(smg);
 assert(capacity(variants[mp5].capacity,*combine(c,l))==36); // keep the selected gun's own capacity and effect
 assert(c.find("demo_magazine")==ar&&c.find("part_001")==smg); // saved part IDs unchanged

 // Sharing changes the token, never permits a failed debit to install for free.
 int token=1,commits=0;
 auto run=[&](bool removeWorks,bool commitWorks){return hazeUpgradeKits::transact(true,[&]{return token;},[&](int n){if(removeWorks)token-=n;},[&](int n){token+=n;},[&]{if(!commitWorks)return false;++commits;return true;});};
 assert(run(false,true)==hazeUpgradeKits::Result::consumptionFailed&&token==1&&commits==0);
 assert(run(true,false)==hazeUpgradeKits::Result::commitFailed&&token==1&&commits==0);
 assert(run(true,true)==hazeUpgradeKits::Result::ok&&token==0&&commits==1);
 assert(run(true,true)==hazeUpgradeKits::Result::missing&&token==0&&commits==1);
 std::cout<<"slot kits, product display rows, class-specific effect bindings and transaction boundaries passed\n";
}
