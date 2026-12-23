#pragma once
#include <cmath>
#include <cstdint>
namespace hazeHardware {
struct Owner {std::uintptr_t adapter=0;std::int32_t user=-1;unsigned kind=0;constexpr bool operator==(const Owner&)const noexcept=default;};
struct Snapshot {
 bool known=false,pressed=false;
 Owner owner{};
 // An unverified device must never extend an old firing/hold-ADS lease.
 // Only a fresh input edge can re-arm it; snapshots cannot create a press.
 constexpr bool release()const noexcept{return !known||!pressed;}
};
constexpr bool gamepadKey(unsigned key) noexcept{return key>=266&&key<282;}
constexpr unsigned family(unsigned device) noexcept{return device==2?1:device<2?0:2;}
template<class Ads,class Gestures>void resetGestures(Ads& ads,Gestures& gestures){ads.reset();gestures.clear();}
inline Snapshot gamepadState(unsigned code,std::uint32_t buttons,float left,float right)noexcept{
 if(code==9||code==10){const auto value=code==9?left:right;
  return std::isfinite(value)&&value>=0.f&&value<=1.f?Snapshot{true,value>0.f}:Snapshot{};
 }
 // Standard button ids are a single bit; 9/10 are the engine trigger ids.
 if(!code||(code&(code-1)))return {};
 return {true,(buttons&code)!=0};
}
}
