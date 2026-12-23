#pragma once
#include <array>
#include <charconv>
#include <cmath>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
namespace ufg {
// Order is the workbook order: assault, SMG, pistol, DMR, sniper; normal/silver.
struct AmmoRaceRates {
 std::array<std::optional<float>,12> cells{};
 std::optional<float> get(unsigned ammoClass,bool silver) const {
  return ammoClass<6?cells[ammoClass*2+(silver?1:0)]:std::nullopt;
 }
};
struct AmmoRaceRow {std::string plugin;unsigned local=0;AmmoRaceRates rates;};
inline std::optional<AmmoRaceRow> parseAmmoRaceRow(std::string_view line) {
 std::array<std::string_view,14> fields{};unsigned count=0;
 while(true){
  if(count==fields.size())return std::nullopt;
  auto at=line.find('|');fields[count++]=line.substr(0,at);
  if(at==std::string_view::npos)break;line.remove_prefix(at+1);
 }
 // Old five-class tables remain valid; omitted shotgun cells use legacy fallback.
 if((count!=12&&count!=14)||fields[0].empty()||fields[1].empty())return std::nullopt;
 AmmoRaceRow row;row.plugin=fields[0];
 auto id=std::from_chars(fields[1].data(),fields[1].data()+fields[1].size(),row.local,16);
 if(id.ec!=std::errc{}||id.ptr!=fields[1].data()+fields[1].size()||row.local==0||row.local>0xffffff)return std::nullopt;
 for(unsigned i=0;i<count-2;++i){
  auto v=fields[i+2];if(v.empty()||v=="-")continue; // preserve legacy fallback for an unspecified cell
  float n=0;auto parsed=std::from_chars(v.data(),v.data()+v.size(),n);
  if(parsed.ec!=std::errc{}||parsed.ptr!=v.data()+v.size()||!std::isfinite(n)||n<0||n>5)return std::nullopt;
  row.rates.cells[i]=n;
 }
 return row;
}
inline float ammoRaceRate(const AmmoRaceRates* row,unsigned ammoClass,bool silver,float legacy){
 if(row)if(auto rate=row->get(ammoClass,silver))return *rate;
 return legacy;
}
// Explicit matrix cells win. Avoid legacy keyword checks when their result
// would be discarded; keep the exact same fallback precedence otherwise.
template<class Fallback>inline float ammoRaceRateLazy(const AmmoRaceRates* row,unsigned ammoClass,bool silver,Fallback&& fallback){
 if(row)if(auto rate=row->get(ammoClass,silver))return *rate;
 return std::forward<Fallback>(fallback)();
}
}
