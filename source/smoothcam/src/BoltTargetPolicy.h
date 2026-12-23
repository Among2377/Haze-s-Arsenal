#pragma once
#include <cmath>
#include <cstdint>
#include <optional>

namespace hazeBoltTarget {
struct Point {float x{},y{},z{};};
inline bool finite(Point p){return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);}
// One current world-reticle sample. No actor, scene, physics or projectile
// pointer survives the callback that produced it.
struct Sample {
 std::uint32_t weapon=0;
 Point point{};
 double time=0;
 void clear(){weapon=0;point={};time=0;}
 void set(std::uint32_t id,Point position,double now){
  if(!id||!finite(position)||!std::isfinite(now)){clear();return;}
  weapon=id;point=position;time=now;
 }
 std::optional<Point> get(std::uint32_t id,double now,double maxAge=.25)const{
  if(!id||id!=weapon||!finite(point)||!std::isfinite(now)||!std::isfinite(maxAge)||
     maxAge<0||now<time||now-time>maxAge)return {};
  return point;
 }
};
}
