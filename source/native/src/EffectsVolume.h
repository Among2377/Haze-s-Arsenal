#pragma once
#include "GameplaySettingsPolicy.h"
#include <array>
namespace hazeEffectsVolume {
// Dedicated children preserve each descriptor's original vanilla category mix.
// No global/vanilla category or dialogue voice is modified.
inline constexpr std::array<unsigned,3> categories{0x3710,0x3711,0x3712};
inline float percent=100.f;
inline void apply(float requested){
    percent=hazeGameplaySettings::gain(requested)*100.f;
    const auto data=RE::TESDataHandler::GetSingleton();if(!data)return;
    unsigned count=0;
    for(const auto local:categories){
        if(auto category=data->LookupForm<RE::BGSSoundCategory>(local,"Haze_Arsenal.esp")){
            category->SetCategoryVolume(percent*.01f);++count;
        }else SKSE::log::warn("Haze effects category missing local={:06X}; install matching ESP",local);
    }
    SKSE::log::info("Haze effects volume={} percent categories={}/{}; dialogue and shared game/UI audio unchanged",percent,count,categories.size());
}
}
