#pragma once
#include <cmath>
#include <cstddef>
#include <cstring>
#include <cstdint>
#include <optional>

namespace hazeBoltOriginPolicy {
// The supported DLL's aligned glm::vec3 has 16-byte storage. The position
// function returns it through an explicit hidden RDX buffer. Its optimized
// caller omits RCX=this because the callee never uses this; RCX is unspecified.
struct alignas(16) Point {float x{},y{},z{},padding{};};
static_assert(sizeof(Point)==16&&alignof(Point)==16);
static_assert(offsetof(Point,x)==0&&offsetof(Point,y)==4&&offsetof(Point,z)==8);
template<class Actor>
using Translate=Point*(*)(void*,Point*,const Actor*,const void*,const void*);
inline bool scope(bool paired,bool mainThread,bool player,bool threeDimensional){
 return paired&&mainThread&&player&&threeDimensional;
}
inline std::optional<Point> copied(const void* position){
 if(!position)return {};
 Point out;
 // Only xyz is defined by callers. Never read a vec3's unused fourth word.
 std::memcpy(&out,position,3*sizeof(float));
 if(!std::isfinite(out.x)||!std::isfinite(out.y)||!std::isfinite(out.z))return {};
 return out;
}
inline void write(Point* destination,const Point& position){
 // Hidden return storage is 16 bytes in the SHA256-verified DLL ABI.
 std::memcpy(destination,&position,sizeof(Point));
}
struct Packet {
 unsigned weapon=0;
 Point origin{};
 bool pending=false;
 void clear(){weapon=0;origin={};pending=false;}
 void arm(unsigned gun,const Point& position){
  clear();if(!gun||!copied(&position))return;
  weapon=gun;origin=position;pending=true;
 }
 std::optional<Point> consume(unsigned gun,const void* input){
  auto received=copied(input);
  const bool matches=pending&&weapon==gun&&received&&
      std::abs(received->x-origin.x)<=.001f&&std::abs(received->y-origin.y)<=.001f&&
      std::abs(received->z-origin.z)<=.001f;
  const auto result=matches?received:std::optional<Point>{};
  clear();return result;
 }
};
}
