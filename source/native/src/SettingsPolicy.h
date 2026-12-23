#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include "GameplaySettingsPolicy.h"
#include "KeyPolicy.h"
#include "../../smoothcam/src/ReticlePolicy.h"
namespace ufg {
// Missing MCM Helper files return zero for all fields, including values which
// cannot legitimately be zero. Never disable working gameplay from that packet.
inline bool settingsReady(std::span<const float> v) {
 if(v.size()!=12&&v.size()!=14&&v.size()!=19&&v.size()!=22&&v.size()!=24&&v.size()!=25&&v.size()!=29&&v.size()!=31&&v.size()!=34&&v.size()!=35&&v.size()!=36&&v.size()!=60&&v.size()!=hazeGameplaySettings::packetSize)return false;
 for(float x:v)if(!std::isfinite(x))return false;
 if(v.size()==hazeGameplaySettings::packetSize&&!hazeGameplaySettings::validTail(v))return false;
 if(v.size()>=19&&(v[14]!=0.f&&v[14]!=1.f||v[15]!=0.f&&v[15]!=1.f||v[16]<0.f||v[16]>2.f||std::floor(v[16])!=v[16]||v[17]<0.f||v[17]>(v.size()>=22?float(hazeReticleStyle::maximum):4.f)||std::floor(v[17])!=v[17]||v[18]<hazeReticleStyle::minimumScale||v[18]>hazeReticleStyle::maximumScale))return false;
 if(v.size()>=22&&(v[19]<0||v[19]>3||std::floor(v[19])!=v[19]||v[20]<0||v[20]>3||std::floor(v[20])!=v[20]||v[21]<.5||v[21]>2))return false;
 if(v.size()>=24&&((v[22]!=0.f&&v[22]!=1.f)||(v[23]!=0.f&&v[23]!=1.f)))return false;
 if(v.size()>=25&&v[24]!=0.f&&v[24]!=1.f)return false;
 if(v.size()>=29&&((v[25]!=0&&v[25]!=1)||(v[26]!=0&&v[26]!=1)||v[28]<0||v[28]>281||(v[28]!=0&&!bindableKey(static_cast<unsigned>(v[28])))||std::floor(v[28])!=v[28]))return false;
 if(v.size()>=31&&(v[29]<0||v[29]>float(hazeReticleStyle::maximum)||std::floor(v[29])!=v[29]||v[30]<hazeReticleStyle::minimumScale||v[30]>hazeReticleStyle::maximumScale))return false;
 if(v.size()>=34)for(unsigned i=31;i<34;++i)if(v[i]<0||v[i]>4||std::floor(v[i])!=v[i])return false;
 if(v.size()>=35&&(v[34]<0||v[34]>95))return false;
 if(v.size()>=36&&(v[35]<1||v[35]>30))return false;
 if(v.size()>=60){
  for(unsigned i=36;i<48;++i)if(v[i]<-1.f||v[i]>float(hazeReticleStyle::maximum)||std::floor(v[i])!=v[i])return false;
  for(unsigned i=48;i<60;++i)if(v[i]!=0.f&&(v[i]<hazeReticleStyle::minimumScale||v[i]>hazeReticleStyle::maximumScale))return false;
 }
 return v[4]>=.6f&&v[4]<=1.8f&&v[5]>=.2f&&v[5]<=1.f&&
        v[10]>=0&&v[10]<=281&&std::floor(v[10])==v[10]&&bindableKey(static_cast<unsigned>(v[10]))&&(v[11]==0||(v[11]>=0&&v[11]<=281&&std::floor(v[11])==v[11]&&bindableKey(static_cast<unsigned>(v[11]))));
}
// (MCM review M1): a reload key the DLL cannot bind (mouse button / wheel 256..265, unset, Esc)
// used to make settingsReady reject the WHOLE packet, so 60+ HUD/recoil/ADS settings silently stopped applying. Only that
// cell is replaced by the key in use (or the default X when that is not bindable either); returns true when it changed.
inline bool repairReloadKey(std::span<float> v, unsigned current) {
 if(v.size()<=10)return false;
 const float k=v[10];
 if(std::isfinite(k)&&k>=0&&k<=281&&std::floor(k)==k&&bindableKey(static_cast<unsigned>(k)))return false;
 v[10]=static_cast<float>(bindableKey(current)?current:defaultReloadKey);
 return true;
}
// Log diagnostic (1.0 F2): first packet index that makes settingsReady fail.
// -1 = accepted, -2 = unsupported packet size. The packet is copied index by
// index over a known-good default packet, so the rule is exactly settingsReady.
inline int settingsRejectIndex(std::span<const float> v) {
 if(settingsReady(v))return -1;
 std::array<float,hazeGameplaySettings::packetSize> ref{};
 ref[4]=1;ref[5]=.92f;ref[10]=45;ref[12]=ref[13]=1;ref[14]=ref[15]=1;ref[18]=ref[21]=ref[30]=1;
 ref[27]=5;ref[34]=60;ref[35]=10;for(unsigned i=36;i<48;++i)ref[i]=-1;
 ref[60]=1;ref[61]=100;ref[62]=1;ref[63]=50;
 const auto n=v.size();
 if(n>ref.size()||!settingsReady(std::span<const float>(ref.data(),n)))return -2;
 for(std::size_t i=0;i<n;++i){ref[i]=v[i];if(!settingsReady(std::span<const float>(ref.data(),n)))return static_cast<int>(i);}
 return -2;
}
inline bool settingsAllZero(std::span<const float> v) {
 for(float x:v)if(x!=0.f)return false;
 return !v.empty();
}
inline const char* settingsFieldName(int i) {
 switch(i){
  case 4:return "HUD scale";case 5:return "HUD opacity";case 10:case 11:return "key binding";
  case 14:return "auto ammo";case 15:return "silver fallback";case 16:return "HUD visibility";case 17:return "hip crosshair style";case 18:return "hip crosshair scale";
  case 19:case 20:case 21:return "action HUD";case 31:case 32:case 33:return "crosshair color";
  case 25:return "ADS enabled";case 26:return "ADS toggle";case 27:return "ADS timeout";case 28:return "melee key";
  case 29:return "ADS crosshair style";case 30:return "ADS crosshair scale";case 34:return "ADS movement";case 35:return "ADS stamina";
  case 60:return "part multiplier";case 61:return "effects volume";case 62:return "pitch toggle";case 63:return "pitch percent";
 }
 if(i>=36&&i<48)return "class crosshair style";
 if(i>=48&&i<60)return "class crosshair scale";
 return "setting";
}
}
