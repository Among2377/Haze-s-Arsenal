#pragma once
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include "PerkValues.h"

// (0.99.6, run-time value table): Data/SKSE/Plugins/HazePerkValues.txt, generated from
// marksmanship/perk_values.json, overrides the Marksmanship rank tables once at kDataLoaded. One line per table:
// name|rank1,rank2,... with exactly the built-in count. A missing file keeps every built-in value; a bad line is rejected
// whole and counted. The ESP perk descriptions do not follow this file (check_perk_descriptions.py checks the JSON).
// each value must lie in its table's meaning-based range (Row::min/max, whole numbers for
// round counts); the old |v|<=1000 sanity bound accepted e.g. -1000 extra rounds.
namespace hazePerkValueTable {
struct Result {unsigned tables=0,rejected=0,changed=0;std::string firstError;};
inline void reset(){for(auto& r:hazePerkValues::rows)std::memcpy(r.values,r.defaults,r.size*sizeof(float));}
inline Result apply(std::istream& in){
 Result res;reset();std::string line;unsigned lineNo=0;std::vector<const hazePerkValues::Row*> seen;
 auto reject=[&](const char* why){++res.rejected;if(res.firstError.empty())res.firstError="line "+std::to_string(lineNo)+": "+why;};
 while(std::getline(in,line)){
  ++lineNo;if(lineNo==1&&line.rfind("\xEF\xBB\xBF",0)==0)line.erase(0,3);
  while(!line.empty()&&(line.back()=='\r'||line.back()==' '))line.pop_back();
  if(line.empty()||line.front()=='#')continue;
  const auto bar=line.find('|');if(bar==std::string::npos){reject("missing |");continue;}
  std::string name=line.substr(0,bar);while(!name.empty()&&name.back()==' ')name.pop_back();
  const hazePerkValues::Row* row=nullptr;for(const auto& r:hazePerkValues::rows)if(name==r.name)row=&r;
  if(!row){reject("unknown table");continue;}
  if(std::find(seen.begin(),seen.end(),row)!=seen.end()){reject("duplicate table");continue;}
  std::vector<float> values;bool ok=true;std::stringstream list(line.substr(bar+1));std::string item;
  while(std::getline(list,item,',')){
   const auto a=item.find_first_not_of(" \t"),b=item.find_last_not_of(" \t");
   if(a==std::string::npos){ok=false;break;}
   const std::string v=item.substr(a,b-a+1);char* end=nullptr;const double d=std::strtod(v.c_str(),&end);
   if(end!=v.c_str()+v.size()||!std::isfinite(d)||std::fabs(d)>1000.0){ok=false;break;}
   values.push_back(static_cast<float>(d));
  }
  if(!ok||values.size()!=row->size){reject(ok?"value count differs from the built-in table":"bad number");continue;}
  if(std::any_of(values.begin(),values.end(),[&](float v){return v<row->min||v>row->max||(row->integer&&v!=std::floor(v));})){reject("value outside the table's valid range");continue;}
  for(std::size_t i=0;i<row->size;++i){res.changed+=row->values[i]!=values[i];row->values[i]=values[i];}
  seen.push_back(row);++res.tables;
 }
 return res;
}
inline Result apply(std::string_view text){std::istringstream in{std::string(text)};return apply(in);}
inline bool load(Result& r,const char* path="Data/SKSE/Plugins/HazePerkValues.txt"){
 std::ifstream in(path,std::ios::binary);if(!in){reset();r={};return false;}r=apply(in);return true;
}
}
