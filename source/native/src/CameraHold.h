#pragma once
#include "CinemacamBridge.h"
#include "DiagLog.h"
#include "AdsPolicy.h"
#include <atomic>
#include <cmath>
// third-person Haze ADS under CINEMACAM keeps the camera where CINEMACAM had it, as the
// SmoothCam patch does (pre-ADS local offset held, normal following, wall collision, FOV zoom only). While Haze holds the
// camera, CINEMACAM leaves it to the game camera, so the position is placed here after PlayerCamera::Update.
// The offset is taken in the player's yaw frame (x right, y forward, z up) from the camera of the frame before the borrow.
namespace hazeCameraHold {
inline bool captured=false;
inline RE::NiPoint3 offset{};
inline int lastState=-1;
inline std::uint64_t captures=0,frames=0,clipped=0,rejected=0;
// M4: CINEMACAM's own FOV (Camera > FOV on) rewrites
// worldFOV each frame, so the one-time ADS zoom write yielded at once. While Haze holds the camera in third person the aim
// zoom is applied here after every camera update on top of whatever base FOV the frame produced, and given back at the end.
inline std::atomic<float> zoomFactor{1.f};   // set by applyAdsCamera: the aim magnification, 1 = no zoom
inline bool zoomOwned=false;
inline float zoomBase=0.f,zoomWritten=0.f;
// M5: CINEMACAM keeps the FOV it finds at ReleaseCamera and hands it back
// at the next RequestCamera, so a zoom still on at the release compounded every aim (85 -> 62 -> 44 -> 30 ...). The zoom is
// now taken off before the release (releaseZoom), and its base is the last third-person FOV seen while Haze did not hold
// the camera - never a value read during the hand-off.
inline float freeFov=0.f;
inline bool usableFov(float v){return std::isfinite(v)&&v>=30.f&&v<=150.f;}
inline void releaseZoom(){
 if(zoomOwned)if(auto c=RE::PlayerCamera::GetSingleton()){
  auto& fov=c->GetRuntimeData2().worldFOV;
  if(std::abs(fov-zoomWritten)<.001f)fov=zoomBase;
 }
 zoomOwned=false;zoomFactor.store(1.f,std::memory_order_release);
}
inline std::uint64_t zoomFrames=0,zoomRebased=0;
inline RE::NiPoint3 toWorld(const RE::NiPoint3& v,float yaw){
 const float s=std::sin(yaw),c=std::cos(yaw);
 return {v.x*c+v.y*s,-v.x*s+v.y*c,v.z};
}
inline RE::NiPoint3 toLocal(const RE::NiPoint3& d,float yaw){
 const float s=std::sin(yaw),c=std::cos(yaw);
 return {d.x*c-d.y*s,d.x*s+d.y*c,d.z};
}
inline int stateOf(RE::PlayerCamera* camera){
 return camera&&camera->currentState?static_cast<int>(camera->currentState->id):-1;
}
inline bool ownsPlayerView(RE::PlayerCamera* camera,RE::PlayerCharacter* p){
 return camera&&p&&camera->cameraRoot&&(!camera->cameraTarget||camera->cameraTarget.get().get()==p)&&!p->IsOnMount()&&!p->IsDead();
}
// Before the engine camera update: capture once per borrow, from the camera CINEMACAM placed last frame.
inline void before(RE::PlayerCamera* camera){
 const int state=stateOf(camera);
 auto p=RE::PlayerCharacter::GetSingleton();
 const bool third=state==static_cast<int>(RE::CameraState::kThirdPerson);
 if(!hazeCinemacam::held.load(std::memory_order_acquire)||!third||!ownsPlayerView(camera,p)){captured=false;lastState=state;return;}
 if(!captured&&lastState==state){
  const auto local=toLocal(camera->cameraRoot->world.translate-p->GetPosition(),p->GetAngleZ());
  if(std::isfinite(local.x)&&std::isfinite(local.y)&&std::isfinite(local.z)&&local.Length()<600.f&&local.z>0.f){
   offset=local;captured=true;++captures;
   static unsigned logs=0;
   if(logs++<16)HAZE_DIAG_INFO("Haze ADS camera hold (CINEMACAM): offset right={:.1f} forward={:.1f} up={:.1f}",offset.x,offset.y,offset.z);
  }else{
   ++rejected;static unsigned logs=0;
   if(logs++<8)SKSE::log::warn("Haze ADS camera hold: camera offset ({:.1f}, {:.1f}, {:.1f}) not usable; game camera kept",local.x,local.y,local.z);
  }
 }
 lastState=state;
}
inline void cast(RE::Actor& actor,const RE::NiPoint3& from,const RE::NiPoint3& to,float& fraction){
 fraction=1.f;
 auto cell=actor.GetParentCell();auto physics=cell?cell->GetbhkWorld():nullptr;if(!physics)return;
 RE::BSReadLockGuard guard(physics->worldLock);
 auto world=physics->GetWorld1();if(!world)return;
 const float scale=RE::bhkWorld::GetWorldScale();
 RE::hkpWorldRayCastInput input{};
 input.from=RE::hkVector4(from.x*scale,from.y*scale,from.z*scale,0.f);
 input.to=RE::hkVector4(to.x*scale,to.y*scale,to.z*scale,0.f);
 RE::CFilter filter{};actor.GetCollisionFilterInfo(filter);
 input.filterInfo.SetSystemGroup(filter.GetSystemGroup());   // the player's own capsule never stops the camera
 input.filterInfo.SetCollisionLayer(RE::COL_LAYER::kCameraPick);
 RE::hkpWorldRayCastOutput output{};
 world->CastRay(input,output);
 if(output.HasHit()&&std::isfinite(output.hitFraction)&&output.hitFraction>=0.f&&output.hitFraction<1.f)fraction=output.hitFraction;
}
// After the engine camera update: place the held camera (rotation stays the game's).
inline void zoom(RE::PlayerCamera* camera){
 auto& fov=camera->GetRuntimeData2().worldFOV;
 const float factor=zoomFactor.load(std::memory_order_acquire);
 const bool held=hazeCinemacam::held.load(std::memory_order_acquire);
 const bool third=stateOf(camera)==static_cast<int>(RE::CameraState::kThirdPerson);
 const bool want=factor>1.f&&std::isfinite(factor)&&factor<=20.f&&held&&third;
 if(!want){
  if(zoomOwned&&std::abs(fov-zoomWritten)<.001f)fov=zoomBase;   // nobody changed it since: give the base back
  zoomOwned=false;
  if(!held&&third&&usableFov(fov))freeFov=fov;
  return;
 }
 if(!std::isfinite(fov)||fov<5.f||fov>150.f)return;
 if(!zoomOwned){
  zoomBase=usableFov(freeFov)?freeFov:(usableFov(fov)?fov:0.f);
  if(zoomBase==0.f)return;   // no trustworthy base yet: no zoom rather than a compounded one
 }
 else if(std::abs(fov-zoomWritten)>.001f&&usableFov(fov)){
  zoomBase=fov;++zoomRebased;   // the camera mod set its base again this frame
  static unsigned logs=0;
  if(logs++<8)HAZE_DIAG_INFO("Haze ADS camera hold (CINEMACAM): base FOV rewritten to {:.2f}; zoom {:.2f}x follows it",fov,factor);
 }
 zoomWritten=hazeADS::zoomFov(zoomBase,factor);fov=zoomWritten;zoomOwned=true;++zoomFrames;
}
inline hazeADS::ZoomLease* firstPersonZoom=nullptr;   // the plugin's lease (main thread), set by applyAdsCamera
inline void after(RE::PlayerCamera* camera){
 zoom(camera);
 if(firstPersonZoom&&stateOf(camera)==static_cast<int>(RE::CameraState::kFirstPerson))firstPersonZoom->hold(camera->GetRuntimeData2().worldFOV);
 if(!captured||!hazeCinemacam::held.load(std::memory_order_acquire))return;
 auto p=RE::PlayerCharacter::GetSingleton();
 if(stateOf(camera)!=static_cast<int>(RE::CameraState::kThirdPerson)||!ownsPlayerView(camera,p)){captured=false;return;}
 const auto base=p->GetPosition();
 const auto wanted=base+toWorld(offset,p->GetAngleZ());
 // Pivot inside the player at the camera height (clamped to the body), then out to the held point.
 const float height=std::clamp(offset.z,30.f,std::max(40.f,p->GetHeight()*.95f));
 const RE::NiPoint3 pivot=base+RE::NiPoint3{0.f,0.f,height};
 auto ray=wanted-pivot;const float length=ray.Length();
 RE::NiPoint3 placed=wanted;
 if(length>1.f){
  float fraction=1.f;cast(*p,pivot,wanted,fraction);
  if(fraction<1.f){
   constexpr float margin=12.f;   // keep the near plane off the wall
   placed=pivot+ray*std::max(0.f,(fraction*length-margin)/length);++clipped;
  }
 }
 auto root=camera->cameraRoot.get();
 if(root->parent){
  const auto& pw=root->parent->world;
  if(!(pw.scale>0.f))return;
  RE::NiMatrix3 t;   // inverse rotation = transpose
  for(int i=0;i<3;++i)for(int j=0;j<3;++j)t.entry[i][j]=pw.rotate.entry[j][i];
  root->local.translate=(t*(placed-pw.translate))/pw.scale;
 }else root->local.translate=placed;
 RE::NiUpdateData update{};root->Update(update);
 ++frames;
}
inline void reset(){captured=false;lastState=-1;zoomOwned=false;freeFov=0.f;zoomFactor.store(1.f);}
inline void report(){
 if(hazeCinemacam::present)SKSE::log::info("Haze ADS camera hold: captures={} frames={} wallClips={} rejected={} zoomFrames={} zoomRebased={}",captures,frames,clipped,rejected,zoomFrames,zoomRebased);
}
}
