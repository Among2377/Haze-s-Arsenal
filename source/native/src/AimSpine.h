#pragma once
#include "DiagLog.h"   // HAZE_DIAG_INFO
#include "AimBridge.h"
#include "GameplaySettingsPolicy.h"
#include <atomic>
#include <algorithm>
#include <numbers>

// B1: drive the optional 3P TDM lean graph during actual ADS. The old head
// tracking chain moved the head, not the firearm. No graph/clip, camera,
// ActorState, head-tracking variable, or projectile change is needed.
namespace hazeAimSpine {
inline RE::BShkbAnimationGraphPtr ownedGraph;
inline float previous=0.f,written=0.f;
inline unsigned logs=0;
inline float lastLogged=100.f;
inline constexpr float limitDegrees=20.f; // TDM's graph also pitches the root.
inline std::atomic_bool enabled=true;
inline std::atomic<float> strengthPercent=hazeGameplaySettings::defaultPitchPercent;
inline void configure(bool active,float percent){
    enabled.store(active,std::memory_order_release);
    strengthPercent.store(std::isfinite(percent)?hazeGameplaySettings::gain(percent)*100.f:hazeGameplaySettings::defaultPitchPercent,std::memory_order_release);
}
// DataLoaded can arrive on a loader thread. The engine owns the player graph
// update, so authorize its writes and restoration using the engine's thread ID.
inline bool onEngineThread(){
#if defined(HAZE_EXPERIMENTAL_TDM_PITCH)
    const auto main=RE::Main::GetSingleton();
    return main&&main->threadID==GetCurrentThreadId();
#else
    return false;
#endif
}
inline const RE::BSFixedString& variable(){
    static const RE::BSFixedString name{"TDM_Pitch"};
    return name;
}
inline bool same(float a,float b){return std::isfinite(a)&&std::abs(a-b)<.001f;}
inline RE::BSAnimationGraphManagerPtr manager(RE::PlayerCharacter* p){
    RE::BSAnimationGraphManagerPtr result;
    if(p)p->GetAnimationGraphManager(result);
    return result;
}
inline bool contains(const RE::BSAnimationGraphManagerPtr& mgr,const RE::BShkbAnimationGraphPtr& graph){
    if(mgr)for(const auto& live:mgr->graphs)if(live.get()==graph.get())return true;
    return false;
}
inline void restoreLocked(const RE::BSAnimationGraphManagerPtr& mgr,const RE::BShkbAnimationGraphPtr& graph,const RE::BSFixedString& name){
    lastLogged=100.f;
    // A perspective switch may activate a different graph in the same
    // manager. Restore the original graph if still attached; never write a
    // replacement graph or override a newer TDM/other-mod value.
    float live=0.f;
    if(contains(mgr,graph)&&graph->GetGraphVariableFloat(name,live)&&same(live,written))
        graph->SetGraphVariableFloat(name,previous);
}
inline void release(RE::PlayerCharacter* p){
    if(!ownedGraph)return;
    auto graph=std::move(ownedGraph);
    auto mgr=manager(p);
    if(!mgr){lastLogged=100.f;return;}
    const auto& name=variable();
    const RE::BSSpinLockGuard graphLock{mgr->GetRuntimeData().updateLock};
    restoreLocked(mgr,graph,name);
}
inline void prepare(RE::PlayerCharacter* p,bool wanted){
    const auto active=enabled.load(std::memory_order_acquire);
    const auto strength=strengthPercent.load(std::memory_order_acquire);
    if(!wanted||!p||!active||strength<=0.f){release(p);return;}
    auto camera=RE::PlayerCamera::GetSingleton();
    if(!camera||!camera->currentState||camera->currentState->id!=RE::CameraState::kThirdPerson||
       (camera->cameraTarget&&camera->cameraTarget.get().get()!=p)){release(p);return;}
    const auto ray=hazeAim::cameraForward();
    const auto aim=ray?ufg::aim::angles(*ray):std::nullopt;
    if(!aim){release(p);return;}
    auto mgr=manager(p);
    if(!mgr){ownedGraph.reset();lastLogged=100.f;return;}
    const auto& name=variable();
    // Match the actor-level engine setter's lock, but limit our write to
    // one graph instead of all graphs. Callers hold no Haze state lock here.
    RE::BShkbAnimationGraphPtr retired;
    const RE::BSSpinLockGuard graphLock{mgr->GetRuntimeData().updateLock};
    const auto index=mgr->GetRuntimeData().activeGraph;
    auto graph=index<mgr->graphs.size()?mgr->graphs[index]:RE::BShkbAnimationGraphPtr{};
    if(ownedGraph&&ownedGraph.get()!=graph.get()){
        retired=std::move(ownedGraph); // Drop ref after the graph lock unlocks.
        restoreLocked(mgr,retired,name);
    }
    if(!graph)return;
    float live=0.f;
    if(!graph->GetGraphVariableFloat(name,live)||!std::isfinite(live)){
        if(ownedGraph){retired=std::move(ownedGraph);lastLogged=100.f;}
        return;
    }
    // Skyrim pitch is positive down. The inspected 3P graph rotates around
    // model -X (local forward is +Y). Havok converts twistAngle from degrees
    // to radians internally; do not send the camera's radians directly.
    const auto target=hazeGameplaySettings::pitchDegrees(aim->first*(180.f/std::numbers::pi_v<float>),active,strength);
    if(same(live,target))return;
    const auto restore=ownedGraph&&same(live,written)?previous:live;
    if(graph->SetGraphVariableFloat(name,target)){
        previous=restore;written=target;ownedGraph=std::move(graph);
    }
}
inline void traceAfterUpdate(RE::PlayerCharacter* p){
    if(!ownedGraph||logs>=16||std::abs(written-lastLogged)<3.f)return;
    float live=0.f;
    {
        auto mgr=manager(p);if(!mgr)return;
        const auto& name=variable();
        const RE::BSSpinLockGuard graphLock{mgr->GetRuntimeData().updateLock};
        if(!contains(mgr,ownedGraph)||!ownedGraph->GetGraphVariableFloat(name,live))return;
    }
    ++logs;lastLogged=written;
    HAZE_DIAG_INFO("Haze ADS TDM pitch degrees: requested={:.2f} afterPlayerUpdate={:.2f}",written,live);
}
}
