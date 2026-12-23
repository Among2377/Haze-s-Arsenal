#pragma once
#include <atomic>
#include "AdsLootPolicy.h"
#include "thirdparty/QuickLootAPI.h"
namespace hazeADS::loot {
using API=QuickLoot::API::QuickLootAPI;
inline bool available=false,initialized=false;
inline std::atomic_bool wanted=false;
inline LootBlockLease lease;
inline void publish(bool aiming){wanted.store(aiming,std::memory_order_release);}
// These callbacks can originate on QuickLoot's thread. Never enter Haze's state
// lock, touch inventory or invoke QuickLoot recursively here.
inline void opening(QuickLoot::API::OpeningLootMenuEvent* event){
    if(event&&wanted.load(std::memory_order_acquire))event->result=QuickLoot::API::HandleResult::kStop;
}
inline void taking(QuickLoot::API::TakingItemEvent* event){
    if(event&&wanted.load(std::memory_order_acquire))event->result=QuickLoot::API::HandleResult::kStop;
}
inline void input(QuickLoot::API::InputActionEvent* event){
    if(event&&wanted.load(std::memory_order_acquire))event->result=QuickLoot::API::HandleResult::kStop;
}
inline void init(){
    if(initialized)return;
    initialized=true;
    available=API::Init("HazeArsenalADS",QuickLoot::API::ApiVersion::kV20);
    if(available){
        API::RegisterOpeningLootMenuHandler(opening);
        API::RegisterTakingItemHandler(taking);
        if(API::IsReady(QuickLoot::API::ApiVersion::kV21))API::RegisterInputActionHandler(input);
    }
    SKSE::log::info("ADS optional QuickLoot IE API connected={}; owned visibility block, no DLL hooks",available);
}
// Only call on the main-thread player update/task queue. QuickLoot owns its
// menu close/reopen sequence; no forced container, global UI flags or SWF edits.
inline void sync(){
    lease.sync(available,wanted.load(std::memory_order_acquire),[]{
        API::DisableLootMenu();
        API::CloseLootMenu(); // also handles an already-open or forced container
    },[]{API::EnableLootMenu();});
}
}
