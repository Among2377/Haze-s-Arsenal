#pragma once
#include <algorithm>
#include <cmath>
#include <span>
namespace hazeGameplaySettings {
inline constexpr unsigned packetSize=64;
inline constexpr float defaultPitchPercent=50.f;
struct Values {float parts=1.f,effectsPercent=100.f;bool pitch=true;float pitchPercent=defaultPitchPercent;};
inline bool validTail(std::span<const float> v){
 return v.size()==packetSize&&std::isfinite(v[60])&&v[60]>=.1f&&v[60]<=10.f&&
  std::isfinite(v[61])&&v[61]>=0.f&&v[61]<=100.f&&(v[62]==0.f||v[62]==1.f)&&
  std::isfinite(v[63])&&v[63]>=0.f&&v[63]<=100.f;
}
inline Values read(std::span<const float> v){
 if(!validTail(v))return {};
 return {v[60],v[61],v[62]!=0.f,v[63]};
}
inline float gain(float percent){return std::isfinite(percent)?std::clamp(percent,0.f,100.f)*.01f:1.f;}
// Reduce the existing bounded 20-degree root pitch; never expand its range.
inline float pitchDegrees(float cameraDegrees,bool enabled,float percent){
 return enabled&&std::isfinite(cameraDegrees)?std::clamp(cameraDegrees,-20.f,20.f)*gain(percent):0.f;
}
}
