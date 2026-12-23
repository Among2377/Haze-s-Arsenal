#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "AimPolicy.h"
#include "Variants.h"
#include "WeaponRegistry.h"
#include <atomic>
#include <chrono>

namespace hazeAim {
inline std::array<RE::TESObjectWEAP*,variants.size()> guns{};
inline std::atomic_uint64_t shots{},rays{},hits{},fallbacks{},invalid{},totalNs{},maxNs{};
inline std::atomic_uint64_t selfHits{};   // camera-ray hits on the player's own collision, passed through
inline std::atomic<float> enginePitch{},engineYaw{},viewPitch{},viewYaw{},shotPitch{},shotYaw{};
inline void init(){
    auto d=RE::TESDataHandler::GetSingleton();
    for(std::size_t i=0;i<variants.size();++i)guns[i]=d->LookupForm<RE::TESObjectWEAP>(variants[i].id,variants[i].owner);
    SKSE::log::info("Haze aim refresh: per-launch first/third-person camera ray and optional short muzzle clearance ray, no polling");
}
inline ufg::aim::Vec vec(RE::NiPoint3 p){return {p.x,p.y,p.z};}
inline std::optional<ufg::aim::Vec> cameraForward(){
    auto camera=RE::PlayerCamera::GetSingleton();if(!camera||!camera->cameraRoot)return {};
    for(auto& child:camera->cameraRoot->GetChildren())if(auto view=netimmerse_cast<RE::NiCamera*>(child.get())){
        RE::NiPoint3 origin,direction;
        if(view->WindowPointToRay(1,1,origin,direction,2.f,2.f))return ufg::aim::unit(vec(direction));
        break;
    }
    return {};
}
struct LaunchGeometry {
    RE::NiPoint3 origin;
    std::optional<ufg::aim::Solution> aim;
    bool usesMuzzle = false;
    const char* why = "no muzzle point";   // the start's reason (log)
    float gap = 0.f;                        // engine origin -> muzzle distance
    float aimDistance = -1.f;               // camera -> aim point (-1: no camera ray)
    unsigned selfSkips = 0;                 // own-collision hits the camera ray passed through
};
inline void cast(RE::hkpWorld& world, RE::Actor& actor, const RE::NiPoint3& start,
                 const RE::NiPoint3& end, RE::hkpWorldRayCastOutput& output){
    const float scale=RE::bhkWorld::GetWorldScale();
    RE::hkpWorldRayCastInput input{};
    input.from=RE::hkVector4(start.x*scale,start.y*scale,start.z*scale,0.f);
    input.to=RE::hkVector4(end.x*scale,end.y*scale,end.z*scale,0.f);
    RE::CFilter filter{};actor.GetCollisionFilterInfo(filter);
    input.filterInfo.SetSystemGroup(filter.GetSystemGroup());
    input.filterInfo.SetCollisionLayer(RE::COL_LAYER::kProjectile);
    input.enableShapeCollectionFilter=true;
    world.CastRay(input,output);
}
inline LaunchGeometry refresh(const RE::Projectile::LaunchData& data, RE::Actor& actor,
                              std::optional<RE::NiPoint3> muzzle){
    LaunchGeometry launch{data.origin,{}};
    auto player=RE::PlayerCharacter::GetSingleton();
    const bool playerShot=player && &actor==player;
    auto camera=playerShot?RE::PlayerCamera::GetSingleton():nullptr;
    bool cameraAim=false;
    if(camera&&camera->currentState){
        const bool own=hazeRegistry::slotOf(data.weaponSource).has_value();
        const bool owned=combat::foreignCamera();
        cameraAim=ufg::aim::eligible(true,own,camera->currentState->id,owned)&&
            (!camera->cameraTarget||camera->cameraTarget.get().get()==player);
    }
    if(!muzzle&&!cameraAim)return launch;
    struct Timer {
        std::chrono::steady_clock::time_point start=std::chrono::steady_clock::now();
        ~Timer(){
            auto ns=std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now()-start).count());
            totalNs.fetch_add(ns,std::memory_order_relaxed);
            auto old=maxNs.load(std::memory_order_relaxed);
            while(old<ns&&!maxNs.compare_exchange_weak(old,ns,std::memory_order_relaxed)){}
            shots.fetch_add(1,std::memory_order_relaxed);
        }
    };
    std::optional<Timer> timer;
    RE::NiPoint3 origin,direction;
    std::optional<ufg::aim::Vec> forward;
    if(cameraAim){
        timer.emplace();
        // Camera child list is small and local. Never retain a scene or physics pointer.
        RE::NiCamera* view=nullptr;
        if(camera->cameraRoot)for(auto& child:camera->cameraRoot->GetChildren()){
            if((view=netimmerse_cast<RE::NiCamera*>(child.get())))break;
        }
        if(view&&view->WindowPointToRay(1,1,origin,direction,2.f,2.f)&&
           ufg::aim::finite(vec(origin))&&ufg::aim::finite(vec(data.origin)))
            forward=ufg::aim::unit(vec(direction));
        if(!forward)++invalid;
    }
    constexpr float range=20000.f;
    float distance=range;
    auto cell=actor.GetParentCell();
    if(muzzle){
        const auto delta=vec(*muzzle)-vec(data.origin);
        const auto gap=ufg::aim::dot(delta,delta);
        constexpr float maxMuzzleOffset=96.f;
        launch.gap=std::isfinite(gap)?std::sqrt(gap):-1.f;
        if(!ufg::aim::finite(vec(data.origin))||!ufg::aim::finite(vec(*muzzle))||
           !std::isfinite(gap)||gap>maxMuzzleOffset*maxMuzzleOffset||data.parentCell!=cell){
            launch.why=data.parentCell!=cell?"other cell":"farther than 96 from the engine origin";
            muzzle.reset();
        }
    }
    if(!muzzle&&!forward)return launch;
    auto physics=cell?cell->GetbhkWorld():nullptr;
    if(physics){
        RE::BSReadLockGuard guard(physics->worldLock);
        if(auto world=physics->GetWorld1()){
            if(muzzle){
                // Keep the engine origin when moving forward would jump a wall,
                // an actor or any other collidable considered by a projectile.
                RE::hkpWorldRayCastOutput obstruction{};
                if((*muzzle-data.origin).SqrLength()>0.0001f)
                    cast(*world,actor,data.origin,*muzzle,obstruction);
                if(!obstruction.HasHit()){
                    launch.origin=*muzzle;
                    launch.usesMuzzle=true;launch.why="muzzle";
                }else launch.why="obstructed between the engine origin and the muzzle";
            }
            if(forward){
                // (0.99.8, third-person scope crouched): a hit on the player's own collision
                // (custom skeleton / Precision body groups the filter does not exclude) no longer ends the ray with the
                // aim at full range - which sent the shot parallel to the view, off by the camera-muzzle gap. The ray
                // continues just past it (at most 4 casts) to the first other surface.
                const auto start=vec(origin),end=start+*forward*range;
                float from=0.f;
                for(unsigned pass=0;pass<4&&from<range;++pass){
                    const auto a=start+*forward*from;
                    RE::hkpWorldRayCastOutput output{};
                    cast(*world,actor,{a.x,a.y,a.z},{end.x,end.y,end.z},output);
                    ++rays;
                    if(!output.HasHit()||!output.rootCollidable||!std::isfinite(output.hitFraction)||output.hitFraction<=0.f||output.hitFraction>1.f)break;
                    const float at=from+(range-from)*output.hitFraction;
                    if(RE::TESHavokUtilities::FindCollidableRef(*output.rootCollidable)==player){from=at+2.f;++launch.selfSkips;++selfHits;continue;}
                    distance=at;++hits;break;
                }
                launch.aimDistance=distance;
            }
        }
    }
    if(!forward)return launch;
    auto solution=ufg::aim::solve(vec(origin),*forward,vec(launch.origin),distance);
    if(launch.usesMuzzle&&(!solution||!solution->converged)){
        // The aim point may be beside or behind the proposed muzzle.
        // Preserve the established close-range camera solution in that case.
        launch.origin=data.origin;
        launch.usesMuzzle=false;launch.why="aim did not converge from the muzzle (close target)";
        solution=ufg::aim::solve(vec(origin),*forward,vec(launch.origin),distance);
    }
    if(!solution){++invalid;return launch;}
    if(!solution->converged)++fallbacks;
    auto viewAngles=*ufg::aim::angles(*forward);
    enginePitch.store(data.angleX,std::memory_order_relaxed);engineYaw.store(data.angleZ,std::memory_order_relaxed);
    viewPitch.store(viewAngles.first,std::memory_order_relaxed);viewYaw.store(viewAngles.second,std::memory_order_relaxed);
    shotPitch.store(solution->pitch,std::memory_order_relaxed);shotYaw.store(solution->yaw,std::memory_order_relaxed);
    launch.aim=solution;
    return launch;
}
inline void report(){
    auto n=shots.load();
    HAZE_DIAG_INFO("Haze aim: shots={} rays={} hits={} selfPassed={} nearFallback={} invalid={} avgUs={:.3f} maxUs={:.3f}",n,rays.load(),hits.load(),selfHits.load(),fallbacks.load(),invalid.load(),n?double(totalNs.load())/n/1000.:0.,double(maxNs.load())/1000.);
    HAZE_DIAG_INFO("Haze aim radians: engine=({:.5f},{:.5f}) camera=({:.5f},{:.5f}) correctedBeforeSpread=({:.5f},{:.5f})",enginePitch.load(),engineYaw.load(),viewPitch.load(),viewYaw.load(),shotPitch.load(),shotYaw.load());
}
}
