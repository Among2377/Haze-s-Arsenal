#pragma once
#include <cmath>
#include <optional>
#include <utility>

namespace ufg::aim {
struct Vec { float x{},y{},z{}; };
inline Vec operator+(Vec a,Vec b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline Vec operator-(Vec a,Vec b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Vec operator*(Vec a,float s){return {a.x*s,a.y*s,a.z*s};}
inline float dot(Vec a,Vec b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline bool finite(Vec v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);}
inline std::optional<Vec> unit(Vec v){
    float n=dot(v,v);
    if(!finite(v)||!std::isfinite(n)||n<1e-8f)return {};
    return v*(1.f/std::sqrt(n));
}
inline std::optional<std::pair<float,float>> angles(Vec direction){
    auto n=unit(direction);if(!n)return {};
    // Skyrim pitch is positive downward; yaw zero faces +Y.
    return std::pair{-std::atan2(n->z,std::hypot(n->x,n->y)),std::atan2(n->x,n->y)};
}
struct Solution { float pitch{},yaw{}; bool converged{}; };
inline std::optional<Solution> worldTarget(Vec muzzle,Vec target,Vec viewForward){
    auto axis=unit(viewForward);const auto delta=target-muzzle;
    if(!axis||!finite(muzzle)||!finite(target)||dot(delta,*axis)<=5.f)return {};
    auto result=angles(delta);if(!result)return {};
    return Solution{result->first,result->second,true};
}
inline std::optional<Solution> solve(Vec camera,Vec forward,Vec muzzle,float distance){
    auto axis=unit(forward);
    if(!axis||!finite(camera)||!finite(muzzle)||!std::isfinite(distance)||distance<=0)return {};
    Vec direction=(camera+*axis*distance)-muzzle;
    // A shoulder camera can see a wall behind the muzzle. Do not turn a shot
    // backward into the player. Keep the current view direction in that case.
    bool converge=dot(direction,*axis)>5.f;
    auto result=angles(converge?direction:*axis);if(!result)return {};
    return Solution{result->first,result->second,converge};
}
inline bool eligible(bool player,bool ownGun,unsigned cameraState,bool cameraOwned){
    return player&&ownGun&&(cameraState==0||cameraState==9)&&!cameraOwned;
}
}
