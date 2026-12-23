#pragma once
#include <algorithm>
#include <cmath>
#include <utility>
namespace ufg {
enum class Material {unknown,standard,silver};
inline Material material(bool builtinSilver,bool keywordSilver,bool registeredStandard){
 if(builtinSilver||keywordSilver)return Material::silver;
 return registeredStandard?Material::standard:Material::unknown;
}
// recoil = the vertical kick (degrees up per shot); horizontal = degrees per shot, bias -1 left .. 0 random .. +1 right.
// projectileSpeed = the gun's scale of its ammunition's projectile speed (UFGGunTuning column 12, pack STAT; 1 = unchanged).
// equipMove = SpeedMult points while this gun is equipped (UFGGunTuning column 13, pack STAT equip_move_speed; 0 = none).
struct GunTuning {float recoil=.45f, spread=.20f, bloom=.12f, maximum=1.2f, recovery=.4f, crouch=.7f, movement=1.5f, horizontal=0.f, bias=0.f, projectileSpeed=1.f, equipMove=0.f;};
// the shot's projectile speed scale = gun x parts (parts: the player's held instance, else 1), 0.25..4; bad input = 1.
constexpr float projectileSpeedScale(float gun,float parts){
 const float g=gun==gun&&gun>0.f?gun:1.f,p=parts==parts&&parts>=0.f?parts:1.f,s=g*p;
 return s==s?(s<.25f?.25f:s>4.f?4.f:s):1.f;
}
struct Bloom {
 double time=0;float amount=0;
 struct Sample {float cone,amount,room;};
 Sample sample(const GunTuning& g,double now,bool crouched,bool moving,float baseScale=1.f,float maxScale=1.f)const{
  // Recovery is fixed degrees/real second; ADS floor/cap factors never scale it.
  const float recovered=std::max(0.f,amount-static_cast<float>(std::max(0.,now-time))*g.recovery);
  const float cap=g.maximum*maxScale;
  const float base=std::min(cap,std::min(g.maximum,g.spread)*baseScale);
  const float room=std::max(0.f,cap-base);
  const float current=std::clamp(recovered,0.f,room);
  return {std::min(cap,base+current)*(crouched?g.crouch:1.f)*(moving?g.movement:1.f),current,room};
 }
 float fire(const GunTuning& g,double now,bool crouched,bool moving,float baseScale=1.f,float maxScale=1.f){
  const auto current=sample(g,now,crouched,moving,baseScale,maxScale);
  // This shot uses the recovered state; its fixed increment affects the next.
  // Commit only the visible amount so ADS exit cannot reveal excess bloom.
  time=now;amount=std::min(current.room,current.amount+g.bloom);
  return current.cone;
 }
};
// Scale the old displayed spread component, leaving the fixed gap independent.
// Round before scaling so 2x doubles the previous displayed pixels even at the cap.
inline unsigned reticleGap(float baseGap,float degrees,float displayScale=1.f){
 const float spread=std::isfinite(degrees)?std::max(0.f,degrees):0.f;
 const auto previous=std::lround(std::clamp(baseGap+8.f*spread,0.f,150.f));
 if(displayScale==1.f)return static_cast<unsigned>(previous);
 const auto fixed=std::lround(baseGap);
 return static_cast<unsigned>(fixed+std::lround((previous-fixed)*displayScale));
}
// Uniform solid-angle cone around the aim vector, including near-vertical aim.
inline std::pair<float,float> spreadAngles(float pitch,float yaw,float cone,float u,float v){
 if(cone<=0.f||u<=0.f)return {pitch,yaw};
 constexpr double rad=.017453292519943295,pi=3.141592653589793;
 // 1-cos(theta) loses small positive cones in float precision. The half-angle
 // identity retains the same uniform solid-angle sample and the same two RNG
 // draws, while avoiding both cancellation steps in cos and sqrt(1-cos^2).
 const double halfSin=std::sin(double(cone)*rad*.5);
 const double h=double(u)*2.*halfSin*halfSin;
 const double cost=1.-h,sint=std::sqrt(std::max(0.,h*(2.-h)));
 const double az=2.*pi*v,a=sint*std::cos(az),b=sint*std::sin(az);
 const double cp=std::cos(double(pitch)),sp=std::sin(double(pitch)),cy=std::cos(double(yaw)),sy=std::sin(double(yaw));
 const double x=cp*sy*cost+cy*a-sp*sy*b,y=cp*cy*cost-sy*a-sp*cy*b,z=-sp*cost-cp*b;
 return {static_cast<float>(-std::atan2(z,std::hypot(x,y))),static_cast<float>(std::atan2(x,y))};
}
struct DamageRate {float normal=1,silver=1;};
inline float damageRate(DamageRate race,bool silver,bool vampire,bool undead){
 if(vampire)return silver?1.1f:.9f;
 // Explicit non-default race rules (including werebeasts) precede generic undead.
 if(race.normal!=1||race.silver!=1)return silver?race.silver:race.normal;
 return undead?(silver?1.f:.5f):1.f;
}
}
