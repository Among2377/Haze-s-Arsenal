#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include "GunTraits.h"
#include "MerchantCatalog.h"
#include "PriceCatalog.h"

// (0.99.6, run-time value table): Data/SKSE/Plugins/HazeGunTable.txt, generated from
// project/weapon_registry/gun_table.json, overrides the numeric fields of the compiled tables once at kDataLoaded,
// so a balance change needs no DLL rebuild. Rows, row order and classification (mode, class, animation, status, flags)
// stay compiled: they are tied to registry keywords and saved slot positions. A missing file keeps every built-in
// value; a line with any bad field is rejected whole (nothing of it applied) and counted. Pure: no SKSE calls here.
namespace hazeGunTable {
struct Result {unsigned guns=0,times=0,ammo=0,rejected=0,changed=0;std::string firstError;};

inline std::vector<std::string_view> split(std::string_view line){
 std::vector<std::string_view> f;std::size_t a=0;
 for(std::size_t i=0;i<=line.size();++i)if(i==line.size()||line[i]=='|'){
  auto v=line.substr(a,i-a);while(!v.empty()&&(v.front()==' '||v.front()=='\t'))v.remove_prefix(1);
  while(!v.empty()&&(v.back()==' '||v.back()=='\t'||v.back()=='\r'))v.remove_suffix(1);f.push_back(v);a=i+1;}
 return f;
}
inline bool number(std::string_view s,double lo,double hi,double& out){
 if(s.empty())return false;const std::string t(s);char* end=nullptr;const double v=std::strtod(t.c_str(),&end);
 if(end!=t.c_str()+t.size()||!std::isfinite(v)||v<lo||v>hi)return false;out=v;return true;
}
inline bool integer(std::string_view s,double lo,double hi,int& out){
 double v=0;if(!number(s,lo,hi,v)||v!=std::floor(v))return false;out=static_cast<int>(v);return true;
}
inline bool local(std::string_view s,unsigned& out){
 if(s.size()<3||s[0]!='0'||(s[1]!='x'&&s[1]!='X'))return false;const std::string t(s.substr(2));char* end=nullptr;
 const auto v=std::strtoul(t.c_str(),&end,16);if(end!=t.c_str()+t.size()||v==0||v>0xFFFFFF)return false;out=static_cast<unsigned>(v);return true;
}
inline int row(unsigned id){for(std::size_t i=0;i<variantDefaults.size();++i)if(variantDefaults[i].id==id)return static_cast<int>(i);return -1;}
inline hazeGun::Timing* posture(hazeGun::Traits& t,std::string_view name){
 if(name=="reloadFirst")return &t.reloadFirst;if(name=="reloadThird")return &t.reloadThird;if(name=="reloadThirdSneak")return &t.reloadThirdSneak;
 if(name=="cycleFirst")return &t.cycleFirst;if(name=="cycleThird")return &t.cycleThird;if(name=="cycleThirdSneak")return &t.cycleThirdSneak;return nullptr;
}
inline hazePrices::Entry* price(unsigned id,bool ammo){for(auto& e:hazePrices::catalog)if(e.local==id&&e.ammo==ammo)return &e;return nullptr;}
inline MerchantGun* merchant(unsigned id){for(auto& m:merchantGuns)if(m.local==id)return &m;return nullptr;}

// Restore the compiled values (start of every load; also used by tests).
inline void reset(){variants=variantDefaults;hazeGun::traits=hazeGun::traitDefaults;hazePrices::catalog=hazePrices::catalogDefaults;merchantGuns=merchantGunDefaults;}

inline Result apply(std::istream& in){
 Result r;reset();std::string line;unsigned lineNo=0;std::vector<unsigned> seenGun,seenAmmo;std::vector<std::pair<unsigned,hazeGun::Timing*>> seenTime;
 auto reject=[&](const char* why){++r.rejected;if(r.firstError.empty())r.firstError="line "+std::to_string(lineNo)+": "+why;};
 while(std::getline(in,line)){
  ++lineNo;if(lineNo==1&&line.rfind("\xEF\xBB\xBF",0)==0)line.erase(0,3);
  std::string_view v(line);while(!v.empty()&&(v.back()=='\r'||v.back()==' '))v.remove_suffix(1);
  if(v.empty()||v.front()=='#')continue;
  const auto f=split(v);unsigned id=0;
  if(f[0]=="GUN"){
   int cap=0,level=0,cost=0;double rate=0,semi=0,l1=0,s1=0,l3=0,s3=0;int idx=-1;
   if(f.size()!=11){reject("GUN needs 11 fields");continue;}
   if(!local(f[1],id)||(idx=row(id))<0||hazeGun::traitDefaults[idx].status!=hazeGun::Status::active){reject("GUN local is not an active gun row");continue;}
   if(std::find(seenGun.begin(),seenGun.end(),id)!=seenGun.end()){reject("duplicate GUN");continue;}
   const bool sold=f[9]!="-";auto* p=price(id,false);auto* m=merchant(id);
   if(!integer(f[2],1,500,cap)||!number(f[3],.001,20,rate)||!number(f[4],0,10,semi)||!number(f[5],.01,30,l1)||!number(f[6],0,30,s1)||
      !number(f[7],.01,30,l3)||!number(f[8],0,30,s3)||(sold&&!integer(f[9],0,10000000,cost))||!integer(f[10],1,100,level)){reject("GUN value out of range");continue;}
   if(sold!=(p!=nullptr)||!m){reject("GUN price/merchant row does not match the built-in catalog");continue;}
   // merchantLevel is the sale tier class (1=T1, 10=T2, 15=T3; MerchantPolicy::saleTier), not a
   // free minimum level. Other values would silently move the gun to another tier, so they are rejected until a policy
   // for separate tier/minimum-level fields is decided. Unlock rules stay Marksmanship 30/50 or player level 10/15.
   if(level!=1&&level!=10&&level!=15){reject("GUN merchantLevel must be 1, 10 or 15 (sale tier T1/T2/T3)");continue;}
   auto& g=variants[idx];const auto before=g;
   g.capacity=cap;g.rate=rate;g.semiInterval=semi;g.firstLength=l1;g.firstSound=s1;g.thirdLength=l3;g.thirdSound=s3;
   r.changed+=(before.capacity!=cap)+(before.rate!=rate)+(before.semiInterval!=semi)+(before.firstLength!=l1)+(before.firstSound!=s1)+(before.thirdLength!=l3)+(before.thirdSound!=s3);
   if(p){r.changed+=p->base!=cost;p->base=cost;}
   r.changed+=m->level!=static_cast<unsigned>(level);m->level=static_cast<unsigned>(level);
   seenGun.push_back(id);++r.guns;
  }else if(f[0]=="TIME"){
   double len=0,snd=0,att=0;int idx=-1;
   if(f.size()!=6){reject("TIME needs 6 fields");continue;}
   if(!local(f[1],id)||(idx=row(id))<0||hazeGun::traitDefaults[idx].status!=hazeGun::Status::active){reject("TIME local is not an active gun row");continue;}
   auto* t=posture(hazeGun::traits[idx],f[2]);
   if(!t){reject("TIME posture unknown");continue;}
   // duplicates by the parsed id and posture (0x1005 == 0x01005 == 0X1005).
   const std::pair<unsigned,hazeGun::Timing*> key{id,t};
   if(std::find(seenTime.begin(),seenTime.end(),key)!=seenTime.end()){reject("duplicate TIME");continue;}
   if(!number(f[3],.01,30,len)||!number(f[4],0,30,snd)||!number(f[5],0,30,att)){reject("TIME value out of range");continue;}
   r.changed+=(t->length!=len)+(t->sound!=snd)+(t->attach!=att);*t={len,snd,att};seenTime.push_back(key);++r.times;
  }else if(f[0]=="AMMO"){
   int cost=0;
   if(f.size()!=3){reject("AMMO needs 3 fields");continue;}
   auto* p=local(f[1],id)?price(id,true):nullptr;
   if(!p){reject("AMMO local is not a built-in ammo price");continue;}
   if(std::find(seenAmmo.begin(),seenAmmo.end(),id)!=seenAmmo.end()){reject("duplicate AMMO");continue;}
   if(!integer(f[2],0,1000000,cost)){reject("AMMO price out of range");continue;}
   r.changed+=p->base!=cost;p->base=cost;seenAmmo.push_back(id);++r.ammo;
  }else reject("unknown record");
 }
 return r;
}
inline Result apply(std::string_view text){std::istringstream in{std::string(text)};return apply(in);}
// kDataLoaded, main thread, before any system copies gun values. Returns false when the file is missing (built-ins kept).
inline bool load(Result& r,const char* path="Data/SKSE/Plugins/HazeGunTable.txt"){
 std::ifstream in(path,std::ios::binary);if(!in){reset();r={};return false;}r=apply(in);return true;
}
}
