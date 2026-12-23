#pragma once
#include "../../native/src/DiagLog.h"   // HAZE_DIAG_INFO
#include "PowerTimePolicy.h"
#include "MinHook.h"
namespace hazeSkill::timeControl {
using SetTime=void(*)(RE::BSTimer*,float,bool);
inline SetTime original=nullptr;
inline PowerTimePolicy policy;
inline std::recursive_mutex timerMutex;
inline bool installed=false;
inline void requested(RE::BSTimer* timer,float value,bool immediate){
    std::scoped_lock guard(timerMutex);
    const auto effective=policy.external(value);
    original(timer,effective,policy.active()&&value>0?true:immediate);
}
inline void sync(Power power,unsigned rank){
    if(!installed)return;
    std::scoped_lock guard(timerMutex);
    if(policy.powerScale()==powerTimeScale(power,rank))return;
    auto timer=RE::BSTimer::GetSingleton();if(!timer)return;
    const float target=policy.change(power,rank,RE::BSTimer::QGlobalTimeMultiplierTarget());
    original(timer,target,true);
    HAZE_DIAG_INFO("Power time: power={} rank={} scale={} background={}",static_cast<unsigned>(power),rank,target,policy.requested());
}
inline void aim(float scale){
    if(!installed)return;
    std::scoped_lock guard(timerMutex);
    if(policy.aimingScale()==scale)return;
    auto timer=RE::BSTimer::GetSingleton();if(!timer)return;
    original(timer,policy.aim(scale,RE::BSTimer::QGlobalTimeMultiplierTarget()),true);
}
inline void install(){
    if(installed)return;
    auto status=MH_Initialize();if(status!=MH_OK&&status!=MH_ERROR_ALREADY_INITIALIZED)return;
    REL::Relocation<std::uintptr_t> entry{RELOCATION_ID(hazeRuntime::timeScaleSE,hazeRuntime::timeScaleAE)};
    status=MH_CreateHook(reinterpret_cast<void*>(entry.address()),reinterpret_cast<void*>(&requested),reinterpret_cast<void**>(&original));
    if(status==MH_OK){
        status=MH_EnableHook(reinterpret_cast<void*>(entry.address()));
        if(status!=MH_OK)MH_RemoveHook(reinterpret_cast<void*>(entry.address()));
    }
    installed=status==MH_OK;
    if(installed)powerTimeChanged=sync;
    SKSE::log::info("Power timer coordinator installed={} status={}",installed,static_cast<int>(status));
}
}
