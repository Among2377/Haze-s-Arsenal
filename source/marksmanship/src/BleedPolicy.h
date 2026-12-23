#pragma once
#include "PerkPolicy.h"
namespace haze::marksmanship {
inline float blueSnakeTick(WeaponClass cls,unsigned rank,float maximum,bool excluded,bool alreadyBleeding){
    if(cls!=WeaponClass::assault||excluded||alreadyBleeding||!std::isfinite(maximum)||maximum<=0)return 0;
    return maximum*rankValue(rank,std::array{.005f,.0075f,.01f});
}
}
