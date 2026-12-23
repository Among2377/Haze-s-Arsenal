// Execute the actual PriceBridge against a small form-lookup facade.
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string_view>
#include <type_traits>
namespace RE {
struct TESValueForm{int value=0;};
struct TESObjectWEAP:TESValueForm{};struct TESAmmo:TESValueForm{};struct TESObjectMISC:TESValueForm{};
struct TESDataHandler{
 std::map<unsigned,TESObjectWEAP> weapons;std::map<unsigned,TESAmmo> ammo;std::map<unsigned,TESObjectMISC> parts;
 inline static TESDataHandler* live=nullptr;
 static TESDataHandler* GetSingleton(){return live;}
 template<class T>T* LookupForm(unsigned local,std::string_view plugin){
  if(plugin!="Haze_Arsenal.esp")return nullptr;
  if constexpr(std::is_same_v<T,TESObjectWEAP>)return &weapons[local];
  else if constexpr(std::is_same_v<T,TESAmmo>)return &ammo[local];
  else{const auto found=parts.find(local);return found==parts.end()?nullptr:&found->second;}
 }
};
}
namespace SKSE::log {template<class...T>void error(const char*,T...){}template<class...T>void info(const char*,T...){} }
#include "../src/PriceBridge.h"
int checks=0;void check(bool pass,const char* name){if(!pass){std::fprintf(stderr,"FAIL %s\n",name);std::exit(1);}++checks;}
int main(int argc,char**){
 // Running with an argument is a fresh process with another authored ESP cohort.
 const int revision=argc>1?901:137;
 RE::TESDataHandler data;
 check(hazePrices::partBases.empty(),"new process starts with no cached prices");
 hazePrices::apply(1,1,2);
 check(hazePrices::partBases.empty(),"initially absent DataHandler captures no defaults");
 RE::TESDataHandler::live=&data;
 const auto invalid=hazePartItems::catalog.front().local;data.parts[invalid].value=-1;
 hazePrices::apply(1,1,2);
 check(hazePrices::partBases.empty()&&data.parts.at(invalid).value==-1,"invalid negative base is not captured or overwritten");
 data.parts.clear();
 std::map<unsigned,int> authored;
 for(const auto& part:hazePartItems::catalog){
  const int base=static_cast<int>(part.value)+revision;
  check(base!=static_cast<int>(part.value),"test ESP base differs from compiled part catalog");
  authored[part.local]=base;
 }
 for(const auto& kit:hazeUpgradeKits::catalog){
  const int base=kit.value+revision+400;
  check(base!=kit.value,"test ESP kit base differs from compiled kit policy");
  authored[kit.local]=base;
 }
 const auto freePart=hazePartItems::catalog.front().local;authored[freePart]=0;
 const auto late=hazeUpgradeKits::catalog.back().local;
 for(auto [local,base]:authored)if(local!=late)data.parts[local].value=base;
 RE::TESDataHandler::live=&data;
 const auto expected=[](int base,float multiplier){return base==0?0:hazePrices::scaled(base,multiplier);};
 const auto verify=[&](float multiplier,bool lateAvailable){
  const auto count=lateAvailable?26u:25u;
  check(data.parts.size()==count&&hazePrices::partBases.size()==count,"only available products captured; missing forms never inserted");
  for(auto [local,base]:authored)if(local!=late||lateAvailable){
   check(data.parts.at(local).value==expected(base,multiplier),"actual bridge scales the initial ESP base, not the last live price");
   check(hazePrices::partBases.at(local)==base,"cached base unchanged across MCM and session reapplication");
  }
 };
 hazePrices::apply(1,1,2);verify(2,false);
 hazePrices::apply(1,1,2);verify(2,false);
 hazePrices::apply(1,1,.1f);verify(.1f,false);
 hazePrices::apply(1,1,10);verify(10,false);
 hazePrices::apply(1,1);verify(1,false);
 check(data.parts.at(freePart).value==0,"zero authored price restores exactly at one multiplier");
 data.parts[late].value=authored.at(late);
 hazePrices::apply(1,1,3);verify(3,true);
 hazePrices::apply(1,1,3);verify(3,true);
 RE::TESDataHandler::live=nullptr;hazePrices::apply(1,1,4);
 check(hazePrices::partBases.size()==26,"temporary DataHandler absence never clears or recaptures bases");
 RE::TESDataHandler::live=&data;hazePrices::apply(1,1);verify(1,true);
 // Even a cached form disappearing and returning with a scaled/stale live
 // value must retain its first-process base rather than capturing that value.
 const auto returning=hazePartItems::catalog.back().local;data.parts.erase(returning);
 hazePrices::apply(1,1,2);
 check(hazePrices::partBases.size()==26&&!data.parts.contains(returning),"missing cached form preserves snapshot without creating a phantom form");
 data.parts[returning].value=987654;hazePrices::apply(1,1);verify(1,true);
 for(const auto& entry:hazePrices::catalog){
  const int live=entry.ammo?data.ammo[entry.local].value:data.weapons[entry.local].value;
  check(live==entry.base,"gun and ammo prices independent of part multiplier");
 }
 std::printf("actual part prices: %d checks passed; fresh ESP revision %d\n",checks,revision);
}
