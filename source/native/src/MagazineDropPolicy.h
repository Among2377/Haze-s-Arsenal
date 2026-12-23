#pragma once
// (0.99.9): a magazine dropped during a reload. Presentation only: no inventory item, no persistent
// reference, no rigid body, nothing saved. A flat box falls, may bounce once, then lies down on its widest face.
// Pure policy (no engine types); tests/magazine_drop.cpp exercises it.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace hazeMagazineDrop {
inline constexpr unsigned hardLimit=16;
struct V3 {
    float x=0,y=0,z=0;
    V3 operator+(V3 b)const{return{x+b.x,y+b.y,z+b.z};}
    V3 operator-(V3 b)const{return{x-b.x,y-b.y,z-b.z};}
    V3 operator*(float k)const{return{x*k,y*k,z*k};}
};
inline float dot(V3 a,V3 b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V3 cross(V3 a,V3 b){return{a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline float length(V3 a){return std::sqrt(dot(a,a));}
inline V3 unit(V3 a,V3 fallback={0,0,1}){const auto l=length(a);return l>.0001f?a*(1.f/l):fallback;}
inline bool finite(V3 a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
struct Quat {
    float x=0,y=0,z=0,w=1;
    Quat operator*(Quat b)const{   // apply b first, then *this
        return {w*b.x+x*b.w+y*b.z-z*b.y,w*b.y-x*b.z+y*b.w+z*b.x,w*b.z+x*b.y-y*b.x+z*b.w,w*b.w-x*b.x-y*b.y-z*b.z};
    }
};
inline Quat normalized(Quat q){
    const float n=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
    return n>.000001f&&std::isfinite(n)?Quat{q.x/n,q.y/n,q.z/n,q.w/n}:Quat{};
}
inline V3 rotate(Quat q,V3 v){
    const V3 u{q.x,q.y,q.z};const auto t=cross(u,v)*2.f;
    return v+t*q.w+cross(u,t);
}
inline Quat axisAngle(V3 axis,float radians){
    const auto a=unit(axis);const float h=radians*.5f,s=std::sin(h);
    return {a.x*s,a.y*s,a.z*s,std::cos(h)};
}
// Shortest rotation taking unit vector a onto unit vector b.
inline Quat between(V3 a,V3 b){
    const float d=std::clamp(dot(a,b),-1.f,1.f);
    if(d>.99999f)return {};
    if(d<-.99999f){
        auto axis=cross(a,std::abs(a.x)<.9f?V3{1,0,0}:V3{0,1,0});
        return axisAngle(axis,3.14159265f);
    }
    const auto c=cross(a,b);
    return normalized({c.x,c.y,c.z,1.f+d});
}
inline Quat blend(Quat a,Quat b,float t){   // normalised lerp along the shorter arc
    const float sign=a.x*b.x+a.y*b.y+a.z*b.z+a.w*b.w<0?-1.f:1.f;
    return normalized({a.x+(b.x*sign-a.x)*t,a.y+(b.y*sign-a.y)*t,a.z+(b.z*sign-a.z)*t,a.w+(b.w*sign-a.w)*t});
}
// Box of the magazine at the moment it leaves the gun, in world space.
struct Box {
    V3 center{},longAxis{1,0,0},thinAxis{0,0,1};
    float halfLong=4,halfMid=1.5f,halfThin=.8f;
};
struct Launch {V3 velocity{};V3 spinAxis{1,0,0};float spinRate=0;};
// v: six numbers in [0,1). The magazine mostly just falls; a little sideways drift and a slow tumble.
inline Launch launch(V3 right,V3 forward,const float v[6]){
    Launch l;
    l.velocity=right*(-10.f+v[0]*20.f)+forward*(-8.f+v[1]*16.f)+V3{0,0,-(25.f+v[2]*25.f)};
    l.spinAxis=unit(right*(v[3]-.5f)+forward*(v[4]-.5f),right);
    l.spinRate=(v[5]<.5f?-1.f:1.f)*(1.5f+std::abs(v[5]-.5f)*5.f);
    return l;
}
struct Body {
    Box box{};
    V3 position{},velocity{},spinAxis{1,0,0};
    Quat rotation{};        // relative to the pose at the drop
    float spinRate=0,age=0;
    bool resting=false,ground=false,settling=false;
    float floor=0,planeX=0,planeY=0,nextProbe=0,settle=0;
    V3 normal{0,0,1},settleFrom{},settleTo{};
    Quat settleRotationFrom{},settleRotationTo{};
    unsigned probes=0,bounces=0;
    void start(const Box& b,const Launch& l){
        *this={};box=b;position=b.center;velocity=l.velocity;spinAxis=l.spinAxis;spinRate=l.spinRate;
    }
    V3 axisLong()const{return rotate(rotation,box.longAxis);}
    V3 axisThin()const{return rotate(rotation,box.thinAxis);}
    V3 axisMid()const{return cross(axisThin(),axisLong());}
    float surface(float x,float y)const{return floor-(normal.x*(x-planeX)+normal.y*(y-planeY))/normal.z;}
    // Half extent of the box along the surface normal in its current orientation.
    float support()const{
        return std::abs(dot(axisLong(),normal))*box.halfLong+std::abs(dot(axisMid(),normal))*box.halfMid+
               std::abs(dot(axisThin(),normal))*box.halfThin;
    }
    bool needsProbe()const{return !resting&&!settling&&age<3.f&&age>=nextProbe&&probes<20;}
    void probed(){++probes;nextProbe=age+.15f;}
    bool setGround(float height,V3 n){
        if(!std::isfinite(height)||!finite(n)||dot(n,n)<.5f)return false;
        n=unit(n);if(n.z<.65f)return false;
        if(height>position.z+4.f)return false;   // never jump up onto a surface overhead
        normal=n;floor=height;planeX=position.x;planeY=position.y;ground=true;return true;
    }
    void noGround(){ground=false;}
    // Returns true when the visual should be removed.
    bool advance(float dt,float lifetime){
        if(!std::isfinite(dt)||dt<=0)return false;
        age+=dt;if(age>=lifetime)return true;
        if(resting)return false;
        // Ground sampling ends at 3 s / 20 samples: without a surface it can never land.
        if(!ground&&!settling&&(age>=3.f||probes>=20))return true;
        float remaining=std::min(dt,.25f);
        while(remaining>.00001f){
            const float h=std::min(remaining,1.f/120.f);remaining-=h;
            if(settling){
                settle=std::min(1.f,settle+h/.14f);
                const float k=settle*settle*(3.f-2.f*settle);
                rotation=blend(settleRotationFrom,settleRotationTo,k);
                position=settleFrom+(settleTo-settleFrom)*k;
                if(settle>=1.f){resting=true;settling=false;velocity={};spinRate=0;break;}
                continue;
            }
            position=position+velocity*h;position.z-=360.f*h*h;velocity.z-=720.f*h;
            rotation=normalized(axisAngle(spinAxis,spinRate*h)*rotation);
            if(!ground)continue;
            const float surfaceZ=surface(position.x,position.y);
            if(position.z>surfaceZ+support()/normal.z)continue;
            const float toward=dot(velocity,normal);
            if(bounces<1&&-toward>90.f){
                ++bounces;position.z=surfaceZ+support()/normal.z;
                const auto tangent=(velocity-normal*toward)*.45f;
                velocity=tangent+normal*(-toward*.18f);spinRate*=.5f;
                continue;
            }
            // Lie down: the thin axis ends along the surface normal, keeping the heading it has now.
            const auto thin=axisThin();const auto target=dot(thin,normal)>=0?normal:normal*-1.f;
            settling=true;settle=0;
            settleRotationFrom=rotation;settleRotationTo=normalized(between(unit(thin),target)*rotation);
            settleFrom=position;
            const auto slide=(velocity-normal*toward)*.03f;   // a short slide, not a roll
            const float x=position.x+slide.x,y=position.y+slide.y;
            settleTo={x,y,surface(x,y)+box.halfThin/normal.z};
        }
        return false;
    }
};
// At most `burst` drops at once, refilled at `rate` per second (a reload cannot drop faster than this anyway).
struct Budget {
    float credit=2;
    void advance(float dt){if(std::isfinite(dt)&&dt>0)credit=std::min(2.f,credit+dt*4.f);}
    bool take(){if(credit<1)return false;credit-=1;return true;}
};
}
