#include <Windows.h>
#include <cmath>
#include <cstdint>
#include <cassert>
namespace SKSE {using PluginHandle=std::uint32_t;inline PluginHandle GetPluginHandle(){return 42;}namespace log{template<class...T>void info(T...){}}}
namespace RE {
 using ActorHandle=unsigned;
 struct NiPoint2{float x=0,y=0;};
 struct CameraState{enum {kThirdPerson=9};unsigned id=9;};
 struct ThirdPersonState:CameraState{NiPoint2 freeRotation;};
 struct StatePtr{ThirdPersonState* p=nullptr;explicit operator bool()const{return p!=nullptr;}auto operator->()const{return p;}auto get()const{return p;}};
 struct PlayerCharacter{float yaw=1;float GetAngleZ(){return yaw;}static PlayerCharacter* GetSingleton();};
 struct PlayerCamera{StatePtr currentState;static PlayerCamera* GetSingleton();};
 inline PlayerCharacter player;inline ThirdPersonState third;inline PlayerCamera camera{{&third}};
 inline PlayerCharacter* PlayerCharacter::GetSingleton(){return &player;}
 inline PlayerCamera* PlayerCamera::GetSingleton(){return &camera;}
}
#include "../src/ShotgunFacing.h"
struct API:TDM_API::IVTDM2{
 using R=TDM_API::APIResult;bool locked=false,directional=true;R request=R::OK,set=R::OK;int requests=0,sets=0,releases=0;float yaw=0;
 unsigned long GetTDMThreadId()const noexcept override{return 0;}
 bool GetDirectionalMovementState()const noexcept override{return directional;}
 bool GetTargetLockState()const noexcept override{return locked;}
 RE::ActorHandle GetCurrentTarget()const noexcept override{return 0;}
 R RequestDisableDirectionalMovement(unsigned)noexcept override{assert(false);return R::NotOwner;}
 R RequestDisableHeadtracking(unsigned)noexcept override{assert(false);return R::NotOwner;}
 unsigned GetDisableDirectionalMovementOwner()const noexcept override{return 0;}
 unsigned GetDisableHeadtrackingOwner()const noexcept override{return 0;}
 R ReleaseDisableDirectionalMovement(unsigned)noexcept override{assert(false);return R::NotOwner;}
 R ReleaseDisableHeadtracking(unsigned)noexcept override{assert(false);return R::NotOwner;}
 R RequestYawControl(unsigned,float speed)noexcept override{assert(speed==1);++requests;return request;}
 R SetPlayerYaw(unsigned,float y)noexcept override{++sets;yaw=y;return set;}
 R ReleaseYawControl(unsigned)noexcept override{++releases;return R::OK;}
};
int main(){
 using namespace hazeShotgunFacing;API a;api=&a;RE::third.freeRotation.x=.5;
 update(false);assert(!owned&&a.requests==0);
 update(true);assert(owned&&a.requests==1&&a.sets==1&&a.yaw==1.5f);
 update(true);assert(a.requests==1&&a.sets==2);
 a.locked=true;update(true);assert(!owned&&a.releases==1);
 a.locked=false;a.request=API::R::AlreadyTaken;update(true);assert(!owned&&a.sets==2);
 a.request=API::R::BadThread;update(true);assert(!owned&&a.sets==2);
 a.request=API::R::OK;update(true);assert(owned);
 a.set=API::R::NotOwner;update(true);assert(!owned);
 a.set=API::R::OK;update(true);assert(owned);update(false);assert(!owned);
 update(true);RE::third.id=0;update(true);assert(!owned);
 RE::third.id=9;update(true);RE::third.freeRotation.x=NAN;update(true);assert(!owned);
 RE::third.freeRotation.x=0;a.directional=false;update(true);assert(!owned);
 api=nullptr;update(true);assert(!owned);
}
