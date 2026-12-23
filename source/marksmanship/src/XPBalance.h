#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

// 0.99.4 TEST: five released classes unchanged, plus provisional shotgun 0.40.
// Class base * global 0.40 * sniper compensation.
// The ESP stores the resulting product; each XP route reads it exactly once. Vanilla Archery uses this PERK's ModSkillUse
// entries; CSF uses its exact same numeric values before AdvanceSkill.
// This multiplier reader itself changes no global Archery or weapon damage.
namespace hazeXP {
inline constexpr float globalMultiplier=.40f;
inline constexpr std::array<float,6> classMultipliers{.60f,.60f,1.f,.80f,1.f,1.f};
inline constexpr std::array<float,6> compensation{1.f,1.f,1.f,1.f,2.50f,1.f};
inline constexpr float policy(unsigned i){return classMultipliers[i]*globalMultiplier*compensation[i];}
inline std::array<float,6> rates{1.f,1.f,1.f,1.f,1.f,1.f};
inline constexpr auto owner="Haze_Arsenal.esp";
inline constexpr RE::FormID perkID=0x2870;
// gun pack P2 (pack_perk_conditions.py) gives the perk HazeClass_<X> conditions; the 0.99.8 ESP has HazeAmmoClass<X>.
inline constexpr std::array<RE::FormID,6> keywordIDs{0x3430,0x3431,0x3432,0x3433,0x3434,0x3435};         // HazeClass_<X>
inline constexpr std::array<RE::FormID,6> legacyKeywordIDs{0x2820,0x2821,0x2822,0x2823,0x2824,0x2825};   // HazeAmmoClass<X>

inline float rate(haze::marksmanship::WeaponClass cls){
    using C=haze::marksmanship::WeaponClass;
    switch(cls){case C::assault:return rates[0];case C::smg:return rates[1];case C::pistol:return rates[2];case C::dmr:return rates[3];case C::sniper:return rates[4];case C::shotgun:return rates[5];default:return 1.f;}
}
inline void synchronize(){
    rates={1.f,1.f,1.f,1.f,1.f,1.f};
    auto d=RE::TESDataHandler::GetSingleton();
    auto perk=d?d->LookupForm<RE::BGSPerk>(perkID,owner):nullptr;
    if(!perk)return; // Original released ESP: preserve original XP.
    std::array<float,6> proposed{};
    std::array<RE::BGSKeyword*,6> keywords{};
    std::array<bool,6> seen{};
    bool valid=perk->perkEntries.size()==keywordIDs.size();
    // One complete keyword set - the one the first entry names - and every entry from that set (never a mix).
    std::array<std::array<RE::BGSKeyword*,6>,2> sets{};
    for(unsigned s=0;s<2;++s)for(unsigned i=0;i<6;++i)sets[s][i]=d->LookupForm<RE::BGSKeyword>((s?legacyKeywordIDs:keywordIDs)[i],owner);
    bool chosen=false;
    if(valid)for(unsigned i=0;i<keywordIDs.size();++i){
        auto item=perk->perkEntries[i];
        if(!item||item->GetType()!=RE::PERK_ENTRY_TYPE::kEntryPoint){valid=false;break;}
        auto e=static_cast<RE::BGSEntryPointPerkEntry*>(item);
        auto data=e->functionData;
        if(e->entryData.entryPoint.get()!=RE::BGSEntryPoint::ENTRY_POINT::kModSkillUse||
           e->entryData.function.get()!=RE::BGSEntryPointFunction::ENTRY_POINT_FUNCTION::kMultiplyValue||
           e->entryData.numArgs!=1||!data||
           data->GetType()!=RE::BGSEntryPointFunctionData::ENTRY_POINT_FUNCTION_DATA::kOneValue||e->conditions.size()!=1){valid=false;break;}
        auto first=e->conditions[0].head;
        auto second=first?first->next:nullptr;
        const auto good=[](RE::TESConditionItem* c){return c&&!c->data.flags.isOR&&
            c->data.flags.opCode==RE::CONDITION_ITEM_DATA::OpCode::kEqualTo&&
            !c->data.flags.global&&!c->data.flags.usesAliases&&!c->data.flags.usePackData&&
            !c->data.flags.swapTarget&&c->data.comparisonValue.f==1.f&&
            !c->data.functionData.params[1]&&
            c->data.object==RE::CONDITIONITEMOBJECT::kSelf;};
        if(!good(first)||!good(second)||second->next||
           first->data.functionData.function!=RE::FUNCTION_DATA::FunctionID::kEPModSkillUsage_IsAdvanceSkill||
           reinterpret_cast<std::uintptr_t>(first->data.functionData.params[0])!=8||
           second->data.functionData.function!=RE::FUNCTION_DATA::FunctionID::kEPModSkillUsage_AdvanceObjectHasKeyword){valid=false;break;}
        if(!chosen){
            for(const auto& set:sets)if(std::find(set.begin(),set.end(),second->data.functionData.params[0])!=set.end()){keywords=set;chosen=true;break;}
            if(!chosen||std::find(keywords.begin(),keywords.end(),nullptr)!=keywords.end()){valid=false;break;}
        }
        // Skyrim sorts entries by rank and descending priority while loading.
        // The class keyword identifies the XP route, regardless of array order.
        unsigned cls=static_cast<unsigned>(keywords.size());
        for(unsigned k=0;k<keywords.size();++k)if(second->data.functionData.params[0]==keywords[k]){cls=k;break;}
        if(cls==keywords.size()||seen[cls]){valid=false;break;}
        proposed[cls]=static_cast<RE::BGSEntryPointFunctionDataOneValue*>(data)->data;
        if(!std::isfinite(proposed[cls])||proposed[cls]<0.f||proposed[cls]>1.f||std::abs(proposed[cls]-policy(cls))>.00001f){valid=false;break;}
        seen[cls]=true;
    }
    if(valid)for(bool present:seen)if(!present){valid=false;break;}
    auto player=RE::PlayerCharacter::GetSingleton();
    if(!valid){
        if(player&&player->HasPerk(perk))player->RemovePerk(perk);
        SKSE::log::error("Haze XP balance: main ESP perk schema mismatch; both custom and vanilla adjustment disabled");
        return;
    }
    rates=proposed;
    // Reconcile once after NewGame/PostLoadGame; no per-frame AddPerk calls.
    if(player&&!player->HasPerk(perk))player->AddPerk(perk);
    SKSE::log::info("Haze XP balance: AR={} SMG={} pistol={} DMR={} sniper={} shotgun={}; vanilla perk enrolled={}",
        rates[0],rates[1],rates[2],rates[3],rates[4],rates[5],player&&player->HasPerk(perk));
}
}
