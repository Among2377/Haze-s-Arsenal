#pragma once
#include <algorithm>
namespace ufg {
struct DryFire {
 double remaining=0;
 void advance(double dt){remaining=std::max(0.,remaining-std::clamp(dt,0.,.25));}
 bool click(int loaded){if(loaded>0||remaining>0)return false;remaining=.25;return true;}
 void clear(){remaining=0;}
};
}
